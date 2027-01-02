#ifndef MULCIBER_PLUGINS_WORKER_PROTOCOL_H_
#define MULCIBER_PLUGINS_WORKER_PROTOCOL_H_

#include <array>
#include <cstdint>

// What the app and mulciber_worker say to each other. Both are always from the same build, so this
// has no versions, and numbers are in the computer's own order.
//
// The app writes one request to the worker's standard input: the length of the rest as
// std::uint64_t, and then these texts, each ended by a zero: "import", "export" or "tool", the
// plugin's library, the file, its extension, the lowest answer of probe() to go on with, and the
// most memory to use in bytes. For an export, the file is only its name without the extension, and
// the objects follow as kObject and kPart messages, ended by kDone without contents. If the input
// ends after that, the worker should stop.
//
// For a tool, its ID is in the place of the file. At the end, there are three more texts for each
// setting: its ID, its SettingKind and its value. The selection follows as for an export, after a
// kFilament message for each filament.
//
// The worker answers on its standard output with messages, each a MessageHeader and its contents.

namespace mulciber {

enum class MessageType : std::uint32_t {
  kNotMine,    // The plugin doesn't know this file. The last message.
  kUnit,       // A double, in millimeters.
  kUp,         // A MulciberUp, before any part or copy.
  kObject,     // Its name.
  kCopy,       // The number of the object as std::uint64_t, and 12 doubles.
  kPart,       // A PartHeader, the name, positions, triangles, the colors of corners,
               // and the filaments of triangles.
  kProgress,   // A double.
  kWarning,    // Text.
  kWrite,      // Bytes for the end of the exported file.
  kCompanion,  // Its extension, a zero, and bytes for the end of that file.
  kDone,       // A MulciberStatus as std::int32_t, and what went wrong. The last message.
  kFilament,   // Its color, as 4 bytes.
  kReplace,    // Like kPart, but for the part with the number `replaces`.
  kRemove,     // The number of a part as std::uint64_t.
};

enum class SettingKind : char {
  kNumber = 'n',
  kWhole = 'i',
  kSwitch = 'b',
  kText = 's',
  kColor = 'c',
  kFilament = 'f',  // Counted from 1, as everywhere between the app and plugins. 0 for none.
};

struct MessageHeader {
  MessageType type = MessageType::kDone;
  std::uint32_t unused = 0;
  std::uint64_t length = 0;  // Of the contents, in bytes.
};
static_assert(sizeof(MessageHeader) == 16);

struct PartHeader {
  std::uint32_t object = 0;
  std::uint8_t has_color = 0;
  std::uint8_t has_corner_colors = 0;
  std::uint8_t role = 0;  // A MulciberRole.
  std::uint8_t is_selected = 0;
  std::array<std::uint8_t, 4> color = {};
  std::uint32_t name_length = 0;
  std::uint64_t vertex_count = 0;
  std::uint64_t triangle_count = 0;
  std::uint32_t replaces = 0;
  std::uint32_t filament = 0;  // Counted from 1, or 0.
  std::uint32_t has_triangle_filaments = 0;
  std::uint32_t unused = 0;
};
static_assert(sizeof(PartHeader) == 48);

// Exit codes of the worker, besides 0. Any other end is a crash.
inline constexpr int kExitTooMuchMemory = 40;
inline constexpr int kExitCanceled = 41;
inline constexpr int kExitBadPlugin = 42;  // It can't be loaded, or is for another version.

}  // namespace mulciber

#endif  // MULCIBER_PLUGINS_WORKER_PROTOCOL_H_
