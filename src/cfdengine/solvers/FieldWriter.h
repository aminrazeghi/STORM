#ifndef FIELDWRITER_H
#define FIELDWRITER_H

#include "DictBuilder.h"
#include "EffectiveCase.h"
#include "Issue.h"

class Catalog;
class ICaseLayout;
class IForkAdapter;

/**
 * FieldWriter — every file of a region's 0/ directory, whichever module or collection
 * the field comes from: its class and dimensions from fields.json, its uniform internal
 * value, and each patch's condition, written by bcTypes.json's render rules. A patch of
 * a constraint type gets that type for every field.
 */
namespace FieldWriter {

QList<Issue> write(const EffectiveRegion &region, const Catalog &catalog, const ICaseLayout &layout,
                   const IForkAdapter &adapter, DictBuilder &builder);

} // namespace FieldWriter

#endif // !FIELDWRITER_H
