#ifndef INITIALIZATIONWRITER_H
#define INITIALIZATIONWRITER_H

#include "DictBuilder.h"
#include "EffectiveCase.h"
#include "Issue.h"

class ICaseLayout;
class IForkAdapter;

/**
 * Dictionaries that prepare a case's mesh and fields before the solver runs, from
 * Selectors: setFieldsDict from a region's initialization items, and topoSetDict for
 * the cell zones addons make.
 */
namespace InitializationWriter {

// The region's setFieldsDict, if it has initialization items: each field an item sets
// starts at its internal value (defaultFieldValues), and each item sets its values in
// its selection, in order; an item selecting everything moves the defaults instead
QList<Issue> writeSetFields(const EffectiveRegion &region, const ICaseLayout &layout, const IForkAdapter &adapter,
                            DictBuilder &builder);
// topoSetDict for every zone an addon makes from a selector: a cell set, then the zone
QList<Issue> writeTopoSet(const EffectiveCase &effective, const ICaseLayout &layout, const IForkAdapter &adapter,
                          DictBuilder &builder);
// Whether the region needs topoSet before the solver
bool needsTopoSet(const EffectiveRegion &region);

} // namespace InitializationWriter

#endif // !INITIALIZATIONWRITER_H
