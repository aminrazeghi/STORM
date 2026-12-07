#include "StlFile.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QMutex>
#include <QMutexLocker>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <vector>
#include <QSaveFile>

#include <cstring>

const QString kUnnamedStlPart = QStringLiteral("whole");

namespace {

const int kBinaryHeader = 84;
const int kBinaryTriangle = 50;

// An ASCII file may not start with "solid" in a binary one's header, and a binary
// one's header may, so only its exact size tells them apart
bool isBinary(const QByteArray &contents) {
	if (contents.size() < kBinaryHeader)
		return false;
	quint32 triangles = 0;
	std::memcpy(&triangles, contents.constData() + 80, sizeof(triangles));
	return contents.size() == kBinaryHeader + qint64(triangles) * kBinaryTriangle;
}

} // namespace

bool isBinaryStl(const QString &path) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		return false;
	const QByteArray header = file.read(kBinaryHeader);
	if (header.size() < kBinaryHeader)
		return false;
	quint32 triangles = 0;
	std::memcpy(&triangles, header.constData() + 80, sizeof(triangles));
	return file.size() == kBinaryHeader + qint64(triangles) * kBinaryTriangle;
}

namespace {

bool isSolidLine(const QByteArray &line) {
	return line == "solid" || line.startsWith("solid ") || line.startsWith("solid\t");
}

QString solidName(const QByteArray &line) {
	const QString name = QString::fromUtf8(line.mid(5)).trimmed();
	return name.isEmpty() ? kUnnamedStlPart : name;
}

QByteArray binaryFacets(const QByteArray &contents) {
	QByteArray text;
	for (qint64 at = kBinaryHeader; at + kBinaryTriangle <= contents.size(); at += kBinaryTriangle) {
		float values[12];
		std::memcpy(values, contents.constData() + at, sizeof(values));
		const auto triple = [&values](int first) {
			return QByteArray::number(values[first], 'g', 9) + ' ' + QByteArray::number(values[first + 1], 'g', 9) + ' ' +
			       QByteArray::number(values[first + 2], 'g', 9) + '\n';
		};
		text += "  facet normal " + triple(0) + "    outer loop\n";
		for (const int corner : {3, 6, 9})
			text += "      vertex " + triple(corner);
		text += "    endloop\n  endfacet\n";
	}
	return text;
}

} // namespace

namespace {

// The names read from each file as it was, as QML asks for them on every change and
// a large file takes a while to read. Workers read STLs too, hence the lock.
struct NamesEntry {
	qint64 size = -1;
	QDateTime modified;
	QStringList names;
};
QMutex namesLock;
QHash<QString, NamesEntry> namesCache;

QStringList readBlockNames(QFile &file) {
	// A binary file is told by its header and size, without reading it all
	const QByteArray header = file.read(kBinaryHeader);
	if (header.size() == kBinaryHeader) {
		quint32 triangles = 0;
		std::memcpy(&triangles, header.constData() + 80, sizeof(triangles));
		if (file.size() == kBinaryHeader + qint64(triangles) * kBinaryTriangle)
			return {kUnnamedStlPart};
	}
	file.seek(0);
	QStringList names;
	while (!file.atEnd()) {
		const QByteArray line = file.readLine().trimmed();
		if (isSolidLine(line))
			names << solidName(line);
	}
	return names;
}

} // namespace

QStringList stlBlockNames(const QString &path) {
	const QFileInfo info(path);
	const qint64 size = info.size();
	const QDateTime modified = info.lastModified();
	{
		QMutexLocker lock(&namesLock);
		const auto found = namesCache.constFind(path);
		if (found != namesCache.constEnd() && found->size == size && found->modified == modified)
			return found->names;
	}
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		return {};
	const QStringList names = readBlockNames(file);
	QMutexLocker lock(&namesLock);
	namesCache.insert(path, NamesEntry{size, modified, names});
	return names;
}

QStringList stlPartNames(const QString &path) {
	QStringList parts;
	for (const QString &name : stlBlockNames(path)) {
		if (!parts.contains(name))
			parts << name;
	}
	return parts;
}

namespace {

// Every triangle's corners as they are written, three a triangle
std::vector<std::array<double, 3>> readCorners(const QByteArray &contents) {
	std::vector<std::array<double, 3>> corners;
	if (isBinary(contents)) {
		for (qint64 at = kBinaryHeader; at + kBinaryTriangle <= contents.size(); at += kBinaryTriangle) {
			float values[12];
			std::memcpy(values, contents.constData() + at, sizeof(values));
			for (const int first : {3, 6, 9})
				corners.push_back({values[first], values[first + 1], values[first + 2]});
		}
	} else {
		for (const QByteArray &line : contents.split('\n')) {
			const QList<QByteArray> words = line.simplified().split(' ');
			if (words.size() == 4 && words[0] == "vertex")
				corners.push_back({words[1].toDouble(), words[2].toDouble(), words[3].toDouble()});
		}
	}
	return corners;
}

} // namespace

namespace {

bool cornersContain(const std::vector<std::array<double, 3>> &corners, const std::array<double, 3> &point);

// The distance from a point to a triangle (Ericson, Real-Time Collision Detection 5.1.5)
double triangleDistance(const std::array<double, 3> &p, const std::array<double, 3> &a, const std::array<double, 3> &b,
                        const std::array<double, 3> &c) {
	const auto sub = [](const std::array<double, 3> &x, const std::array<double, 3> &y) {
		return std::array<double, 3>{x[0] - y[0], x[1] - y[1], x[2] - y[2]};
	};
	const auto dot = [](const std::array<double, 3> &x, const std::array<double, 3> &y) { return x[0] * y[0] + x[1] * y[1] + x[2] * y[2]; };
	const auto at = [](const std::array<double, 3> &origin, const std::array<double, 3> &u, double s, const std::array<double, 3> &v, double t) {
		return std::array<double, 3>{origin[0] + s * u[0] + t * v[0], origin[1] + s * u[1] + t * v[1], origin[2] + s * u[2] + t * v[2]};
	};
	const auto length = [&](const std::array<double, 3> &x) { return std::sqrt(dot(x, x)); };
	const auto ab = sub(b, a), ac = sub(c, a), ap = sub(p, a);
	const double d1 = dot(ab, ap), d2 = dot(ac, ap);
	if (d1 <= 0 && d2 <= 0)
		return length(ap);
	const auto bp = sub(p, b);
	const double d3 = dot(ab, bp), d4 = dot(ac, bp);
	if (d3 >= 0 && d4 <= d3)
		return length(bp);
	const double vc = d1 * d4 - d3 * d2;
	if (vc <= 0 && d1 >= 0 && d3 <= 0)
		return length(sub(p, at(a, ab, d1 / (d1 - d3), ac, 0)));
	const auto cp = sub(p, c);
	const double d5 = dot(ab, cp), d6 = dot(ac, cp);
	if (d6 >= 0 && d5 <= d6)
		return length(cp);
	const double vb = d5 * d2 - d1 * d6;
	if (vb <= 0 && d2 >= 0 && d6 <= 0)
		return length(sub(p, at(a, ab, 0, ac, d2 / (d2 - d6))));
	const double va = d3 * d6 - d5 * d4;
	if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
		const double w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
		return length(sub(p, at(b, sub(c, b), w, ab, 0)));
	}
	const double denominator = 1 / (va + vb + vc);
	return length(sub(p, at(a, ab, vb * denominator, ac, vc * denominator)));
}

} // namespace

bool stlInteriorPoint(const QString &path, std::array<double, 3> &point) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		return false;
	const std::vector<std::array<double, 3>> corners = readCorners(file.readAll());
	if (corners.size() < 3)
		return false;
	std::array<double, 3> low = corners.front(), high = corners.front();
	for (const auto &corner : corners) {
		for (int axis = 0; axis < 3; ++axis) {
			low[axis] = std::min(low[axis], corner[axis]);
			high[axis] = std::max(high[axis], corner[axis]);
		}
	}
	// Candidates: a grid across the bounding box, off its middle planes and round fractions,
	// where cell faces would be; and, for a thin shape a grid misses (a tube's wall, a
	// plate), the middle of the solid across from each of its largest triangles, along the
	// triangle's normal. The one inside farthest from the surface wins
	std::vector<std::array<double, 3>> candidates;
	constexpr int kSteps = 7;
	for (int i = 0; i < kSteps; ++i) {
		for (int j = 0; j < kSteps; ++j) {
			for (int k = 0; k < kSteps; ++k) {
				const int index[3] = {i, j, k};
				std::array<double, 3> candidate;
				for (int axis = 0; axis < 3; ++axis)
					candidate[axis] = low[axis] + (index[axis] + 0.5 + 0.0137 * (axis + 1)) / kSteps * (high[axis] - low[axis]);
				candidates.push_back(candidate);
			}
		}
	}
	const auto sub = [](const std::array<double, 3> &a, const std::array<double, 3> &b) {
		return std::array<double, 3>{a[0] - b[0], a[1] - b[1], a[2] - b[2]};
	};
	const auto cross = [](const std::array<double, 3> &a, const std::array<double, 3> &b) {
		return std::array<double, 3>{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
	};
	const auto dot = [](const std::array<double, 3> &a, const std::array<double, 3> &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
	std::vector<std::pair<double, size_t>> byArea;
	for (size_t at = 0; at + 2 < corners.size(); at += 3) {
		const auto n = cross(sub(corners[at + 1], corners[at]), sub(corners[at + 2], corners[at]));
		byArea.push_back({dot(n, n), at});
	}
	std::sort(byArea.begin(), byArea.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	const double diagonal = std::sqrt(dot(sub(high, low), sub(high, low)));
	for (size_t c = 0; c < std::min<size_t>(byArea.size(), 64); ++c) {
		const size_t at = byArea[c].second;
		std::array<double, 3> n = cross(sub(corners[at + 1], corners[at]), sub(corners[at + 2], corners[at]));
		const double length = std::sqrt(dot(n, n));
		if (!(length > 0))
			continue;
		for (double &component : n)
			component /= length;
		std::array<double, 3> centre;
		for (int axis = 0; axis < 3; ++axis)
			centre[axis] = (corners[at][axis] + corners[at + 1][axis] + corners[at + 2][axis]) / 3;
		// Both ways, as the triangles may face either way: the nearest surface across
		for (const double sign : {-1.0, 1.0}) {
			const std::array<double, 3> direction{sign * n[0], sign * n[1], sign * n[2]};
			const std::array<double, 3> start{centre[0] + 1e-9 * diagonal * direction[0], centre[1] + 1e-9 * diagonal * direction[1],
			                                  centre[2] + 1e-9 * diagonal * direction[2]};
			double nearest = std::numeric_limits<double>::max();
			for (size_t other = 0; other + 2 < corners.size(); other += 3) {
				if (other == at)
					continue;
				const auto edge1 = sub(corners[other + 1], corners[other]);
				const auto edge2 = sub(corners[other + 2], corners[other]);
				const auto h = cross(direction, edge2);
				const double det = dot(edge1, h);
				if (std::abs(det) < 1e-300)
					continue;
				const auto sv = sub(start, corners[other]);
				const double u = dot(sv, h) / det;
				if (u < 0 || u > 1)
					continue;
				const auto q = cross(sv, edge1);
				const double v = dot(direction, q) / det;
				if (v < 0 || u + v > 1)
					continue;
				const double t = dot(edge2, q) / det;
				if (t > 0)
					nearest = std::min(nearest, t);
			}
			if (nearest < std::numeric_limits<double>::max())
				candidates.push_back({start[0] + direction[0] * nearest / 2, start[1] + direction[1] * nearest / 2,
				                      start[2] + direction[2] * nearest / 2});
		}
	}
	double best = -1;
	for (const std::array<double, 3> &candidate : candidates) {
		if (!cornersContain(corners, candidate))
			continue;
		double nearest = std::numeric_limits<double>::max();
		for (size_t at = 0; at + 2 < corners.size() && nearest > best; at += 3)
			nearest = std::min(nearest, triangleDistance(candidate, corners[at], corners[at + 1], corners[at + 2]));
		if (nearest > best) {
			best = nearest;
			point = candidate;
		}
	}
	return best > 0;
}

double stlThickness(const QString &path) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		return 0;
	const std::vector<std::array<double, 3>> corners = readCorners(file.readAll());
	if (corners.size() < 3)
		return 0;
	const auto sub = [](const std::array<double, 3> &a, const std::array<double, 3> &b) {
		return std::array<double, 3>{a[0] - b[0], a[1] - b[1], a[2] - b[2]};
	};
	const auto cross = [](const std::array<double, 3> &a, const std::array<double, 3> &b) {
		return std::array<double, 3>{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
	};
	const auto dot = [](const std::array<double, 3> &a, const std::array<double, 3> &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
	std::array<double, 3> low = corners.front(), high = corners.front();
	for (const auto &corner : corners) {
		for (int axis = 0; axis < 3; ++axis) {
			low[axis] = std::min(low[axis], corner[axis]);
			high[axis] = std::max(high[axis], corner[axis]);
		}
	}
	const double diagonal = std::sqrt(dot(sub(high, low), sub(high, low)));
	if (!(diagonal > 0))
		return 0;
	const size_t count = corners.size() / 3;
	std::vector<std::pair<double, size_t>> byArea;
	byArea.reserve(count);
	for (size_t at = 0; at + 2 < corners.size(); at += 3) {
		const auto n = cross(sub(corners[at + 1], corners[at]), sub(corners[at + 2], corners[at]));
		byArea.push_back({dot(n, n), at});
	}
	std::partial_sort(byArea.begin(), byArea.begin() + std::min<size_t>(64, count), byArea.end(),
	                  [](const auto &a, const auto &b) { return a.first > b.first; });
	std::vector<size_t> samples;
	for (size_t c = 0; c < std::min<size_t>(64, count); ++c)
		samples.push_back(byArea[c].second);
	const size_t stride = std::max<size_t>(1, count / 64);
	for (size_t triangle = stride / 2; triangle < count && samples.size() < 128; triangle += stride)
		samples.push_back(3 * triangle);
	std::vector<double> across;
	for (const size_t at : samples) {
		std::array<double, 3> n = cross(sub(corners[at + 1], corners[at]), sub(corners[at + 2], corners[at]));
		const double length = std::sqrt(dot(n, n));
		if (!(length > 0))
			continue;
		for (double &component : n)
			component /= length;
		std::array<double, 3> centre;
		for (int axis = 0; axis < 3; ++axis)
			centre[axis] = (corners[at][axis] + corners[at + 1][axis] + corners[at + 2][axis]) / 3;
		double nearest = std::numeric_limits<double>::max();
		for (const double sign : {-1.0, 1.0}) {
			const std::array<double, 3> direction{sign * n[0], sign * n[1], sign * n[2]};
			for (size_t other = 0; other + 2 < corners.size(); other += 3) {
				if (other == at)
					continue;
				const auto edge1 = sub(corners[other + 1], corners[other]);
				const auto edge2 = sub(corners[other + 2], corners[other]);
				const auto h = cross(direction, edge2);
				const double det = dot(edge1, h);
				if (std::abs(det) < 1e-300)
					continue;
				const auto sv = sub(centre, corners[other]);
				const double u = dot(sv, h) / det;
				if (u < 0 || u > 1)
					continue;
				const auto q = cross(sv, edge1);
				const double v = dot(direction, q) / det;
				if (v < 0 || u + v > 1)
					continue;
				const double t = dot(edge2, q) / det;
				// A neighbour at the triangle's own edge is not across from it
				if (t > 1e-5 * diagonal)
					nearest = std::min(nearest, t);
			}
		}
		if (nearest < std::numeric_limits<double>::max())
			across.push_back(nearest);
	}
	if (across.empty())
		return 0;
	std::sort(across.begin(), across.end());
	return across[across.size() / 10];
}

bool stlContains(const QString &path, const std::array<double, 3> &point) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		return false;
	return cornersContain(readCorners(file.readAll()), point);
}

namespace {

bool cornersContain(const std::vector<std::array<double, 3>> &corners, const std::array<double, 3> &point) {
	// A direction unlikely to graze an edge or lie in a face of a meshed shape
	const std::array<double, 3> direction{0.5773, 0.5779, 0.5767};
	const auto sub = [](const std::array<double, 3> &a, const std::array<double, 3> &b) {
		return std::array<double, 3>{a[0] - b[0], a[1] - b[1], a[2] - b[2]};
	};
	const auto cross = [](const std::array<double, 3> &a, const std::array<double, 3> &b) {
		return std::array<double, 3>{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
	};
	const auto dot = [](const std::array<double, 3> &a, const std::array<double, 3> &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
	int crossings = 0;
	for (size_t at = 0; at + 2 < corners.size(); at += 3) {
		// Möller–Trumbore: the ray from the point crosses this triangle ahead of it
		const auto edge1 = sub(corners[at + 1], corners[at]);
		const auto edge2 = sub(corners[at + 2], corners[at]);
		const auto h = cross(direction, edge2);
		const double det = dot(edge1, h);
		if (std::abs(det) < 1e-300)
			continue;
		const auto s = sub(point, corners[at]);
		const double u = dot(s, h) / det;
		if (u < 0 || u > 1)
			continue;
		const auto q = cross(s, edge1);
		const double v = dot(direction, q) / det;
		if (v < 0 || u + v > 1)
			continue;
		if (dot(edge2, q) / det > 0)
			++crossings;
	}
	return crossings % 2 == 1;
}

} // namespace

bool stlBounds(const QString &path, std::array<double, 3> &min, std::array<double, 3> &max) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		return false;
	const std::vector<std::array<double, 3>> corners = readCorners(file.readAll());
	if (corners.empty())
		return false;
	min = max = corners.front();
	for (const auto &corner : corners) {
		for (int i = 0; i < 3; ++i) {
			min[i] = std::min(min[i], corner[i]);
			max[i] = std::max(max[i], corner[i]);
		}
	}
	return true;
}

QByteArray placedStl(const QString &path, const std::array<double, 3> &centre, double scale,
                     const std::array<double, 3> &translate, const QString &solid) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		return {};
	std::vector<std::array<double, 3>> corners = readCorners(file.readAll());
	if (corners.size() < 3)
		return {};
	for (auto &corner : corners) {
		for (int i = 0; i < 3; ++i)
			corner[i] = centre[i] + scale * (corner[i] - centre[i]) + translate[i];
	}
	QByteArray out = "solid " + solid.toUtf8() + '\n';
	const auto number = [](double value) { return QByteArray::number(std::abs(value) < 1e-30 ? 0.0 : value, 'g', 10); };
	for (size_t at = 0; at + 2 < corners.size(); at += 3) {
		const auto &a = corners[at];
		const auto &b = corners[at + 1];
		const auto &c = corners[at + 2];
		const std::array<double, 3> u{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
		const std::array<double, 3> v{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
		std::array<double, 3> n{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
		const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
		if (length > 0)
			n = {n[0] / length, n[1] / length, n[2] / length};
		out += "  facet normal " + number(n[0]) + ' ' + number(n[1]) + ' ' + number(n[2]) + "\n    outer loop\n";
		for (const auto *corner : {&a, &b, &c})
			out += "      vertex " + number((*corner)[0]) + ' ' + number((*corner)[1]) + ' ' + number((*corner)[2]) + '\n';
		out += "    endloop\n  endfacet\n";
	}
	out += "endsolid " + solid.toUtf8() + '\n';
	return out;
}

StlClosure stlClosure(const QString &path) {
	StlClosure closure;
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		return closure;
	const QByteArray contents = file.readAll();
	closure.solids = stlPartNames(path).size();

	// Corners as they are written, so the same point in two triangles is one vertex
	const std::vector<std::array<double, 3>> corners = readCorners(contents);
	closure.triangles = int(corners.size() / 3);
	if (closure.triangles == 0)
		return closure;

	// Points closer than a tiny fraction of the surface's size are the same point
	std::array<double, 3> low = corners.front(), high = corners.front();
	for (const auto &corner : corners) {
		for (int axis = 0; axis < 3; ++axis) {
			low[axis] = std::min(low[axis], corner[axis]);
			high[axis] = std::max(high[axis], corner[axis]);
		}
	}
	const double size = std::sqrt((high[0] - low[0]) * (high[0] - low[0]) + (high[1] - low[1]) * (high[1] - low[1]) +
	                              (high[2] - low[2]) * (high[2] - low[2]));
	const double tolerance = size > 0 ? size * 1e-9 : 1e-12;
	std::map<std::array<long long, 3>, int> ids;
	const auto idOf = [&](const std::array<double, 3> &point) {
		const std::array<long long, 3> key{std::llround(point[0] / tolerance), std::llround(point[1] / tolerance),
		                                   std::llround(point[2] / tolerance)};
		return ids.try_emplace(key, int(ids.size())).first->second;
	};

	// Per undirected edge: uses running from the lower id to the higher, and the reverse
	std::map<std::pair<int, int>, std::pair<int, int>> uses;
	for (size_t triangle = 0; triangle + 2 < corners.size(); triangle += 3) {
		const int corner[3] = {idOf(corners[triangle]), idOf(corners[triangle + 1]), idOf(corners[triangle + 2])};
		for (int side = 0; side < 3; ++side) {
			const int from = corner[side], to = corner[(side + 1) % 3];
			if (from == to)
				continue;
			auto &count = uses[{std::min(from, to), std::max(from, to)}];
			(from < to ? count.first : count.second)++;
		}
	}
	for (const auto &[edge, count] : uses) {
		const int total = count.first + count.second;
		if (total == 1)
			closure.openEdges++;
		else if (total > 2)
			closure.nonManifoldEdges++;
		else if (count.first == 2 || count.second == 2)
			closure.misorientedEdges++;
	}
	return closure;
}

bool writeStlWithPatches(const QString &source, const QString &target, const QVector<StlPatch> &patches, QString *error) {
	QFile input(source);
	if (!input.open(QIODevice::ReadOnly)) {
		*error = QStringLiteral("Cannot read %1.").arg(source);
		return false;
	}
	const QByteArray contents = input.readAll();

	// Each part's facets, copied as they are so no coordinate changes
	QStringList order;
	QMap<QString, QByteArray> facets;
	if (isBinary(contents)) {
		order << kUnnamedStlPart;
		facets[kUnnamedStlPart] = binaryFacets(contents);
	} else {
		QString current;
		bool inside = false;
		for (const QByteArray &line : contents.split('\n')) {
			const QByteArray trimmed = line.trimmed();
			if (isSolidLine(trimmed)) {
				current = solidName(trimmed);
				inside = true;
				if (!order.contains(current))
					order << current;
			} else if (trimmed.startsWith("endsolid")) {
				inside = false;
			} else if (inside) {
				facets[current] += line + '\n';
			}
		}
	}

	QByteArray output;
	const auto writeSolid = [&output](const QString &name, const QByteArray &body) {
		const QByteArray utf8 = name.toUtf8();
		output += "solid " + utf8 + '\n' + body + "endsolid " + utf8 + '\n';
	};
	for (const StlPatch &patch : patches) {
		QByteArray body;
		for (const QString &part : patch.parts) {
			body += facets.value(part);
			order.removeAll(part);
		}
		if (body.isEmpty()) {
			*error = QStringLiteral("Patch %1 has no triangles in %2.").arg(patch.name, source);
			return false;
		}
		writeSolid(patch.name, body);
	}
	for (const QString &part : order)
		writeSolid(part, facets.value(part));

	QSaveFile file(target);
	if (!file.open(QIODevice::WriteOnly) || file.write(output) != output.size() || !file.commit()) {
		*error = QStringLiteral("Cannot write %1.").arg(target);
		return false;
	}
	return true;
}

bool removeEmptyStlSolids(const QString &path, QString *error) {
	QFile input(path);
	if (!input.open(QIODevice::ReadOnly)) {
		*error = QStringLiteral("Cannot read %1.").arg(path);
		return false;
	}
	const QByteArray contents = input.readAll();
	input.close();
	if (isBinary(contents))
		return true;

	QByteArray output, block;
	bool inside = false, hasFacet = false, removed = false;
	for (const QByteArray &line : contents.split('\n')) {
		const QByteArray trimmed = line.trimmed();
		if (!inside && isSolidLine(trimmed)) {
			inside = true;
			hasFacet = false;
			block = line + '\n';
		} else if (inside) {
			block += line + '\n';
			hasFacet = hasFacet || trimmed.startsWith("facet");
			if (trimmed.startsWith("endsolid")) {
				inside = false;
				if (hasFacet)
					output += block;
				else
					removed = true;
			}
		} else if (!trimmed.isEmpty()) {
			output += line + '\n';
		}
	}
	if (inside)
		output += block;
	if (!removed)
		return true;

	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(output) != output.size() || !file.commit()) {
		*error = QStringLiteral("Cannot write %1.").arg(path);
		return false;
	}
	return true;
}

bool renameStlSolid(const QString &path, const QString &from, const QString &to, QString *error) {
	QFile input(path);
	if (!input.open(QIODevice::ReadOnly)) {
		*error = QStringLiteral("Cannot read %1.").arg(path);
		return false;
	}
	const QByteArray contents = input.readAll();
	input.close();
	if (isBinary(contents)) {
		*error = QStringLiteral("A binary STL has one part, with no name to change.");
		return false;
	}

	QByteArray output;
	bool renamed = false;
	QByteArrayList lines = contents.split('\n');
	// split leaves an empty last item for a file ending in a newline
	if (!lines.isEmpty() && lines.last().isEmpty())
		lines.removeLast();
	// The endsolid that closes a renamed block, whatever name it repeats
	bool inside = false;
	for (const QByteArray &line : lines) {
		const QByteArray trimmed = line.trimmed();
		if (isSolidLine(trimmed) && solidName(trimmed) == from) {
			output += line.left(line.indexOf("solid")) + "solid " + to.toUtf8() + '\n';
			renamed = inside = true;
		} else if (inside && trimmed.startsWith("endsolid")) {
			output += line.left(line.indexOf("endsolid")) + "endsolid " + to.toUtf8() + '\n';
			inside = false;
		} else {
			output += line + '\n';
		}
	}
	if (!renamed) {
		*error = QStringLiteral("%1 has no part named %2.").arg(QFileInfo(path).fileName(), from);
		return false;
	}
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(output) != output.size() || !file.commit()) {
		*error = QStringLiteral("Cannot write %1.").arg(path);
		return false;
	}
	// A name of the same length may leave the size and time as they were
	QMutexLocker lock(&namesLock);
	namesCache.remove(path);
	return true;
}
