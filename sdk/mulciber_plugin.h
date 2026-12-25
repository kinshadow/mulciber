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
#define MULCIBER_INTERFACE_MINOR 1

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

/* Not ended by a zero. `data` may be NULL if `length` is 0. */
typedef struct MulciberString {
  const char* data;
  uint64_t length;
} MulciberString;

/* One import. Only valid until import_file() returns. */
typedef struct MulciberJob MulciberJob;

/* A mesh to show. The host copies everything before add_part() returns. */
typedef struct MulciberPart {
  uint32_t struct_size;
  uint32_t object;        /* From add_object(). */
  MulciberString name;    /* May be empty. */
  const float* positions; /* x, y and z of each vertex. z is up. */
  uint64_t vertex_count;
  const uint32_t* triangles; /* 3 vertices each, counterclockwise when seen from outside. */
  uint64_t triangle_count;
  const uint8_t* color; /* Red, green, blue and alpha, or NULL for none. */
  /*
   * The same for each corner of each triangle, or NULL. A triangle whose corners all have an alpha
   * of 0 gets the color above.
   */
  const uint8_t* corner_colors;
} MulciberPart;

/* What a plugin can ask the app to do. Stays valid as long as the plugin is loaded. */
typedef struct MulciberHost {
  uint32_t struct_size;
  uint32_t interface_major;
  uint32_t interface_minor;

  /* The size of the file in bytes. */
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

  /* `fraction` goes from 0 to 1. If it returns 1, clean up and return MULCIBER_CANCELED soon. */
  int32_t (*report_progress)(MulciberJob* job, double fraction);
  /* Something that the user should know about the file, although it was read. */
  void (*add_warning)(MulciberJob* job, MulciberString text);
  /* Why the import failed. Call it before returning something other than MULCIBER_OK. */
  void (*set_error)(MulciberJob* job, MulciberString text);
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

typedef struct MulciberPlugin {
  uint32_t struct_size;
  uint32_t interface_major; /* MULCIBER_INTERFACE_MAJOR and _MINOR. */
  uint32_t interface_minor;
  const MulciberImporter* importer; /* NULL if it has none. */
} MulciberPlugin;

typedef const MulciberPlugin* (*MulciberPluginInit)(const MulciberHost* host);

/* Every plugin defines this. Returns NULL if it can't work with this host. */
MULCIBER_EXPORT const MulciberPlugin* mulciber_plugin_init(const MulciberHost* host);

#ifdef __cplusplus
}
#endif

#endif /* MULCIBER_PLUGIN_H_ */
