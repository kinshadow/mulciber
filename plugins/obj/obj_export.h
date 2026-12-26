#ifndef MULCIBER_PLUGINS_OBJ_OBJ_EXPORT_H_
#define MULCIBER_PLUGINS_OBJ_OBJ_EXPORT_H_

#include "mulciber_plugin.hpp"

namespace mulciber_plugins {

// Objects become `o` lines, and parts `g` lines. Colors of parts and of whole triangles become
// materials in an MTL file. Where colors blend inside triangles, or there are too many, they are
// written after the positions instead, which many programs read too.
void ExportObj(const mulciber_sdk::Job& job);

}  // namespace mulciber_plugins

#endif  // MULCIBER_PLUGINS_OBJ_OBJ_EXPORT_H_
