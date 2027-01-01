/*
 * The interface between Mulciber and its native plugins. Plain C, so that a plugin can be built
 * with any compiler. Licensed under Apache-2.0, like the app.
 *
 * Version 0: anything may change until version 1.0.
 *
 * A plugin is a shared library that exports mulciber_plugin_init(). It runs in a program of its
 * own, so an error in it can't harm the app. The host calls a plugin from one thread. A plugin may
 * use others, but may call the host only from that one.
 *
 * Every struct starts with its size, so that later versions can add fields at the end. Set it with
 * sizeof. Text is UTF-8. Whoever allocates memory also frees it.
 */
#ifndef MULCIBER_PLUGIN_H_
#define MULCIBER_PLUGIN_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MULCIBER_INTERFACE_MAJOR 0
#define MULCIBER_INTERFACE_MINOR 4

#if defined(_WIN32)
#define MULCIBER_EXPORT __declspec(dllexport)
#else
#define MULCIBER_EXPORT __attribute__((visibility("default")))
#endif

typedef int32_t MulciberStatus;
enum {
  MULCIBER_OK = 0,
  MULCIBER_FAILED = 1,      /* For a reason that isn't listed. */
  MULCIBER_DAMAGED = 2,     /* The file isn't what it should be. */
  MULCIBER_UNSUPPORTED = 3, /* The file is fine, but the plugin can't read it. */
  MULCIBER_CANNOT_READ = 4,
  MULCIBER_OUT_OF_MEMORY = 5,
  MULCIBER_CANCELED = 6
};

/* What points up in a file. */
typedef int32_t MulciberUp;
enum {
  MULCIBER_UP_Z = 0,
  MULCIBER_UP_Y = 1,
  MULCIBER_UP_X = 2,
  MULCIBER_UP_MINUS_Z = 3,
  MULCIBER_UP_MINUS_Y = 4,
  MULCIBER_UP_MINUS_X = 5
};

/* What the slicer does with a part. */
typedef int32_t MulciberRole;
enum {
  MULCIBER_ROLE_SOLID = 0,
  MULCIBER_ROLE_HOLE = 1,
  MULCIBER_ROLE_MODIFIER = 2,
  MULCIBER_ROLE_SUPPORT_BLOCKER = 3,
  MULCIBER_ROLE_SUPPORT_ENFORCER = 4
};

/* Not ended by a zero. `data` may be NULL if `length` is 0. */
typedef struct MulciberString {
  const char* data;
  uint64_t length;
} MulciberString;

/* One import, export or run of a tool. Only valid until import_file() and so on return. */
typedef struct MulciberJob MulciberJob;

/*
 * A mesh. The host copies everything before add_part() returns. What get_part() gives stays valid
 * until export_file() or run_tool() returns. Set everything that isn't used to 0.
 */
typedef struct MulciberPart {
  uint32_t struct_size;
  uint32_t object;        /* From add_object(), or counted from 0 if the app gave it. */
  MulciberString name;    /* May be empty. */
  const float* positions; /* x, y and z of each vertex. z is up, unless set_up() was called. */
  uint64_t vertex_count;
  const uint32_t* triangles; /* 3 vertices each, counterclockwise when seen from outside. */
  uint64_t triangle_count;
  const uint8_t* color; /* Red, green, blue and alpha, or NULL for none. */
  /*
   * The same for each corner of each triangle, or NULL. A triangle whose corners all have an alpha
   * of 0 gets the color above.
   */
  const uint8_t* corner_colors;

  /* Only for tools, since 0.4. */
  MulciberRole role;
  int32_t is_selected; /* 0 if the user chose only other parts of the object. */
  /* The filament it is printed with, counted from 1, or 0 for none. */
  uint32_t filament;
  /*
   * Only for what a tool gives: a filament for each triangle, counted from 1. Triangles with a 0
   * keep what they had, or have the one of the part. NULL if that is so for all.
   */
  const uint32_t* triangle_filaments;
} MulciberPart;

/* What a plugin can ask the app to do. Stays valid as long as the plugin is loaded. */
typedef struct MulciberHost {
  uint32_t struct_size;
  uint32_t interface_major;
  uint32_t interface_minor;

  /* For importers. The size of the file in bytes. */
  uint64_t (*file_size)(MulciberJob* job);
  /* Returns how many bytes were read. Fewer than asked for only at the end, or after an error. */
  uint64_t (*read_file)(MulciberJob* job, uint64_t offset, void* buffer, uint64_t length);
  /*
   * Reads a small file beside this one, such as its materials, and calls `receive` with all of it
   * before returning. Names that lead out of the folder are refused.
   */
  MulciberStatus (*read_neighbor)(MulciberJob* job, MulciberString name,
                                  void (*receive)(void* context, const void* data, uint64_t length),
                                  void* context);

  /* How many millimeters a unit is. Call it only if the file says so. */
  MulciberStatus (*set_unit)(MulciberJob* job, double millimeters);
  /* Starts an object, and gives its number. Without a name, it gets that of the file. */
  MulciberStatus (*add_object)(MulciberJob* job, MulciberString name, uint32_t* number);
  MulciberStatus (*add_part)(MulciberJob* job, const MulciberPart* part);

  /* For both. `fraction` goes from 0 to 1. If it returns 1, clean up and return MULCIBER_CANCELED
   * soon. */
  int32_t (*report_progress)(MulciberJob* job, double fraction);
  /*
   * Something that the user should know about the file, although it was read or written, such as
   * what the format can't hold.
   */
  void (*add_warning)(MulciberJob* job, MulciberString text);
  /* Why it failed. Call it before returning something other than MULCIBER_OK. */
  void (*set_error)(MulciberJob* job, MulciberString text);

  /* For exporters, since 0.2. The name that the file will have, without folder and extension. */
  MulciberString (*file_name)(MulciberJob* job);
  uint32_t (*object_count)(MulciberJob* job);
  MulciberString (*object_name)(MulciberJob* job, uint32_t object);
  /* Parts are in the order of their objects, in millimeters, and where they are in the world. */
  uint32_t (*part_count)(MulciberJob* job);
  /* Set part->struct_size first. */
  MulciberStatus (*get_part)(MulciberJob* job, uint32_t number, MulciberPart* part);
  /* Adds to the end of the file. The file appears only if the export succeeds. */
  MulciberStatus (*write_file)(MulciberJob* job, const void* data, uint64_t length);
  /*
   * The same for a second file with the same name and this extension, such as "mtl". Only those
   * that plugin.json lists as companions of the format are accepted.
   */
  MulciberStatus (*write_companion)(MulciberJob* job, MulciberString extension, const void* data,
                                    uint64_t length);

  /*
   * For importers, since 0.3. The host then turns every part and copy, so that this points up. Call
   * it before add_part() and add_copy(), which would otherwise fail.
   */
  MulciberStatus (*set_up)(MulciberJob* job, MulciberUp up);
  /*
   * Shows an object from add_object() at one more place, without its mesh being stored again. The
   * 12 numbers turn a point of the object into one of the copy, row by row:
   * x' = m[0] * x + m[1] * y + m[2] * z + m[3], and so on. It may also be mirrored.
   */
  MulciberStatus (*add_copy)(MulciberJob* job, uint32_t object, const double* transform);

  /*
   * For tools, since 0.4. object_count(), object_name(), part_count() and get_part() give what is
   * selected, with all parts of each object, in millimeters and where it is in the world. An object
   * with several copies is given once, and all of its copies change with it.
   *
   * add_part() can add to these objects, and to new ones from add_object(), whose numbers follow.
   */
  /* A number, a switch as 0 or 1, or a filament, counted from 1. */
  MulciberStatus (*get_number)(MulciberJob* job, MulciberString setting, double* value);
  /* A text, the ID of a choice, or a color such as "#ff8000". */
  MulciberStatus (*get_text)(MulciberJob* job, MulciberString setting, MulciberString* value);
  uint32_t (*filament_count)(MulciberJob* job);
  /* Red, green, blue and alpha of a filament, counted from 1. */
  MulciberStatus (*get_filament)(MulciberJob* job, uint32_t number, uint8_t* color);
  /*
   * Gives a part from get_part() another mesh, or the same one with other painting. It keeps its
   * name, role and filament. The app carries over colors and painting where triangle_filaments has
   * nothing, and ignores the other fields.
   */
  MulciberStatus (*replace_part)(MulciberJob* job, uint32_t number, const MulciberPart* part);
  MulciberStatus (*remove_part)(MulciberJob* job, uint32_t number);
} MulciberHost;

typedef struct MulciberProbe {
  uint32_t struct_size;
  uint32_t head_length;
  const uint8_t* head; /* The first bytes of the file, at most 64 KiB. */
  uint64_t file_size;
  MulciberString extension; /* In lower case and without the dot. May be empty. */
} MulciberProbe;

typedef struct MulciberImporter {
  uint32_t struct_size;
  /* From 0 (not a file for this importer) to 100 (certain). Goes by contents first. */
  int32_t (*probe)(const MulciberProbe* probe);
  MulciberStatus (*import_file)(MulciberJob* job);
} MulciberImporter;

typedef struct MulciberExporter {
  uint32_t struct_size;
  /* `extension` is that of the file, in lower case and without the dot. */
  MulciberStatus (*export_file)(MulciberJob* job, MulciberString extension);
} MulciberExporter;

typedef struct MulciberTools {
  uint32_t struct_size;
  /* `tool` is its ID in plugin.json. Nothing changes unless it returns MULCIBER_OK. */
  MulciberStatus (*run_tool)(MulciberJob* job, MulciberString tool);
} MulciberTools;

typedef struct MulciberPlugin {
  uint32_t struct_size;
  uint32_t interface_major; /* MULCIBER_INTERFACE_MAJOR and _MINOR. */
  uint32_t interface_minor;
  const MulciberImporter* importer; /* NULL if it has none. */
  const MulciberExporter* exporter; /* The same. */
  const MulciberTools* tools;       /* The same. */
} MulciberPlugin;

typedef const MulciberPlugin* (*MulciberPluginInit)(const MulciberHost* host);

/* Every plugin defines this. Returns NULL if it can't work with this host. */
MULCIBER_EXPORT const MulciberPlugin* mulciber_plugin_init(const MulciberHost* host);

#ifdef __cplusplus
}
#endif

#endif /* MULCIBER_PLUGIN_H_ */
