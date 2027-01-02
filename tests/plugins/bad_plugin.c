/*
 * A plugin that behaves badly on purpose. A file for it starts with "bad", a space, and the name of
 * what to do. In C, which proves that the interface needs no C++.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mulciber_plugin.h"

static const MulciberHost* host;

static MulciberString text(const char* value) {
  MulciberString result;
  result.data = value;
  result.length = strlen(value);
  return result;
}

static const float positions[] = {0, 0, 0, 10, 0, 0, 0, 10, 0, 0, 0, 10};
static const uint32_t triangles[] = {0, 2, 1, 0, 1, 3, 1, 2, 3, 2, 0, 3};
static const uint32_t wrong_triangles[] = {0, 2, 1, 0, 1, 4000000000U};

static MulciberStatus add_mesh(MulciberJob* job, const uint32_t* corners, uint64_t count) {
  static const uint8_t color[] = {255, 0, 0, 255};
  MulciberPart part;
  uint32_t object = 0;
  MulciberStatus status = host->add_object(job, text("Thing"), &object);
  if (status != MULCIBER_OK) {
    return status;
  }
  memset(&part, 0, sizeof(part));
  part.struct_size = sizeof(part);
  part.object = object;
  part.name = text("Part\nof it");
  part.positions = positions;
  part.vertex_count = 4;
  part.triangles = corners;
  part.triangle_count = count;
  part.color = color;
  return host->add_part(job, &part);
}

static void receive(void* context, const void* data, uint64_t length) {
  (void)data;
  *(uint64_t*)context = length;
}

static int can_read(MulciberJob* job, const char* name) {
  uint64_t length = 0;
  return host->read_neighbor(job, text(name), receive, &length) == MULCIBER_OK && length > 0;
}

static MulciberStatus import_file(MulciberJob* job) {
  char action[32];
  uint64_t length = host->read_file(job, 4, action, sizeof(action) - 1);
  action[length] = '\0';

  if (strcmp(action, "nothing") == 0) {
    puts("printing must not disturb the results");
    host->set_unit(job, 25.4);
    host->add_warning(job, text("a warning"));
    return add_mesh(job, triangles, 4);
  }
  if (strcmp(action, "crash") == 0) {
    add_mesh(job, triangles, 4);
    abort();
  }
  if (strcmp(action, "hang") == 0) {
    volatile int forever = 1;
    host->report_progress(job, 0.5);
    while (forever) {
    }
  }
  if (strcmp(action, "wait") == 0) {
    while (!host->report_progress(job, 0.5)) {
    }
    return MULCIBER_CANCELED;
  }
  if (strcmp(action, "memory") == 0) {
    for (;;) {
      const size_t size = (size_t)1 << 20;
      /* Without volatile, compilers may leave out memory that nobody reads. */
      void* volatile memory = malloc(size);
      if (memory == NULL) {
        return MULCIBER_OUT_OF_MEMORY;
      }
      memset(memory, 1, size);
    }
  }
  if (strcmp(action, "flood") == 0) {
    MulciberStatus status = add_mesh(job, triangles, 4);
    while (status == MULCIBER_OK) {
      host->add_warning(job, text("again"));
    }
    return status;
  }
  if (strcmp(action, "wrong index") == 0) {
    return add_mesh(job, wrong_triangles, 2);
  }
  if (strcmp(action, "neighbor") == 0) {
    static const char* const refused[] = {"../neighbor.txt",
                                          "/etc/passwd",
                                          "a/../../neighbor.txt",
                                          "C:\\Windows\\win.ini",
                                          "\\\\server\\file",
                                          "a\\..\\..\\b",
                                          "",
                                          "missing.txt"};
    size_t i;
    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); ++i) {
      if (can_read(job, refused[i])) {
        host->set_error(job, text(refused[i]));
        return MULCIBER_FAILED;
      }
    }
    return can_read(job, "neighbor.txt") ? add_mesh(job, triangles, 4) : MULCIBER_FAILED;
  }
  if (strcmp(action, "copies") == 0) {
    static const double moved[] = {1, 0, 0, 0, 0, 1, 0, 100, 0, 0, 1, 0};
    MulciberStatus status = host->set_up(job, MULCIBER_UP_Y);
    if (status == MULCIBER_OK) {
      status = add_mesh(job, triangles, 4);
    }
    if (host->set_up(job, MULCIBER_UP_X) == MULCIBER_OK ||
        host->add_copy(job, 1, moved) == MULCIBER_OK) {
      host->set_error(job, text("accepted something wrong"));
      return MULCIBER_FAILED;
    }
    return status == MULCIBER_OK ? host->add_copy(job, 0, moved) : status;
  }
  if (strcmp(action, "flat copy") == 0) {
    static const double flat[] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};
    const MulciberStatus status = add_mesh(job, triangles, 4);
    return status == MULCIBER_OK ? host->add_copy(job, 0, flat) : status;
  }
  if (strcmp(action, "empty") == 0) {
    return MULCIBER_OK;
  }
  host->set_error(job, text("unknown action"));
  return MULCIBER_DAMAGED;
}

static int32_t probe(const MulciberProbe* file) {
  return file->head_length >= 4 && memcmp(file->head, "bad ", 4) == 0 ? 100 : 0;
}

/* What to do is the name of the first object. */
static MulciberStatus export_file(MulciberJob* job, MulciberString extension) {
  const MulciberString name = host->object_name(job, 0);
  (void)extension;
  host->write_file(job, "half", 4);
  if (name.length == 5 && memcmp(name.data, "crash", 5) == 0) {
    abort();
  }
  if (name.length == 4 && memcmp(name.data, "fail", 4) == 0) {
    host->set_error(job, text("no luck"));
    return MULCIBER_FAILED;
  }
  if (name.length == 9 && memcmp(name.data, "companion", 9) == 0) {
    host->write_companion(job, text("txt"), "surprise", 8);
  }
  if (name.length == 4 && memcmp(name.data, "wait", 4) == 0) {
    while (!host->report_progress(job, 0.5)) {
    }
    return MULCIBER_CANCELED;
  }
  return MULCIBER_OK;
}

/* A tool with the name of what it does wrong, except for the first two. */
static int is(MulciberString value, const char* expected) {
  return value.length == strlen(expected) && memcmp(value.data, expected, strlen(expected)) == 0;
}

/* Cuts off one triangle, paints the first, and adds a hole and a new object with two copies. */
static MulciberStatus do_everything(MulciberJob* job) {
  static const double moved[] = {1, 0, 0, 100, 0, 1, 0, 0, 0, 0, 1, 0};
  static uint32_t filaments[1000];
  MulciberPart part;
  MulciberPart added;
  MulciberString word;
  uint8_t color[4];
  double number = 0;
  uint32_t object = 0;
  MulciberStatus status;
  part.struct_size = sizeof(part);
  if (host->object_count(job) != 1 || host->part_count(job) != 2 ||
      host->get_part(job, 1, &part) != MULCIBER_OK || part.role != MULCIBER_ROLE_MODIFIER ||
      host->get_part(job, 0, &part) != MULCIBER_OK || !part.is_selected || part.filament != 2 ||
      part.triangle_count > 1000) {
    host->set_error(job, text("the selection is wrong"));
    return MULCIBER_FAILED;
  }
  if (host->get_number(job, text("number"), &number) != MULCIBER_OK || number != 2.5 ||
      host->get_text(job, text("word"), &word) != MULCIBER_OK || !is(word, "two") ||
      host->get_number(job, text("word"), &number) == MULCIBER_OK ||
      host->get_text(job, text("number"), &word) == MULCIBER_OK ||
      host->get_number(job, text("missing"), &number) == MULCIBER_OK) {
    host->set_error(job, text("the settings are wrong"));
    return MULCIBER_FAILED;
  }
  if (host->filament_count(job) != 2 || host->get_filament(job, 0, color) == MULCIBER_OK ||
      host->get_filament(job, 3, color) == MULCIBER_OK ||
      host->get_filament(job, 2, color) != MULCIBER_OK || color[1] != 255) {
    host->set_error(job, text("the filaments are wrong"));
    return MULCIBER_FAILED;
  }
  filaments[0] = 1;
  part.triangle_filaments = filaments;
  part.triangle_count -= 1;
  status = host->replace_part(job, 0, &part);
  if (status == MULCIBER_OK) {
    status = host->remove_part(job, 1);
  }
  memset(&added, 0, sizeof(added));
  added.struct_size = sizeof(added);
  added.positions = positions;
  added.vertex_count = 4;
  added.triangles = triangles;
  added.triangle_count = 4;
  added.role = MULCIBER_ROLE_HOLE;
  if (status == MULCIBER_OK) {
    status = host->add_part(job, &added);
  }
  if (status == MULCIBER_OK) {
    status = add_mesh(job, triangles, 4);
  }
  if (host->replace_part(job, 2, &part) == MULCIBER_OK ||
      host->remove_part(job, 2) == MULCIBER_OK ||
      host->add_object(job, text(""), &object) != MULCIBER_OK || object != 2) {
    host->set_error(job, text("accepted something wrong"));
    return MULCIBER_FAILED;
  }
  return status == MULCIBER_OK ? host->add_copy(job, 1, moved) : status;
}

/* Removes the selected part if its switch says so, paints it with a filament or takes a triangle
 * away if there is none, and repeats a text. For tests of how the app shows settings. */
static MulciberStatus do_as_told(MulciberJob* job) {
  static uint32_t filaments[1000];
  MulciberPart part;
  MulciberString word;
  double removes = 0;
  double filament = 0;
  double size = 0;
  char line[200];
  uint64_t i;
  part.struct_size = sizeof(part);
  if (host->get_part(job, 0, &part) != MULCIBER_OK || part.triangle_count > 1000 ||
      host->get_number(job, text("removes"), &removes) != MULCIBER_OK ||
      host->get_number(job, text("filament"), &filament) != MULCIBER_OK ||
      host->get_number(job, text("size"), &size) != MULCIBER_OK ||
      host->get_text(job, text("word"), &word) != MULCIBER_OK || word.length > 100) {
    return MULCIBER_FAILED;
  }
  snprintf(line, sizeof(line), "%.*s %.2f", (int)word.length, word.data, size);
  host->add_warning(job, text(line));
  if (removes != 0) {
    return host->remove_part(job, 0);
  }
  for (i = 0; i < part.triangle_count; ++i) {
    filaments[i] = (uint32_t)filament;
  }
  part.triangle_filaments = filaments;
  if (filament == 0) {
    part.triangle_count -= 1;
  }
  return host->replace_part(job, 0, &part);
}

static MulciberStatus run_tool(MulciberJob* job, MulciberString tool) {
  static const double moved[] = {1, 0, 0, 100, 0, 1, 0, 0, 0, 0, 1, 0};
  static const uint32_t missing_filament[] = {99, 99, 99, 99};
  MulciberPart part;
  if (is(tool, "everything")) {
    return do_everything(job);
  }
  if (is(tool, "told")) {
    return do_as_told(job);
  }
  if (is(tool, "add")) {
    return add_mesh(job, triangles, 4);
  }
  if (is(tool, "nothing")) {
    return MULCIBER_OK;
  }
  if (is(tool, "crash")) {
    host->remove_part(job, 0);
    abort();
  }
  if (is(tool, "wait")) {
    while (!host->report_progress(job, 0.5)) {
    }
    return MULCIBER_CANCELED;
  }
  if (is(tool, "move_selected")) {
    return host->add_copy(job, 0, moved);
  }
  memset(&part, 0, sizeof(part));
  part.struct_size = sizeof(part);
  part.positions = positions;
  part.vertex_count = 4;
  part.triangles = is(tool, "wrong_index") ? wrong_triangles : triangles;
  part.triangle_count = is(tool, "wrong_index") ? 2 : 4;
  part.role = is(tool, "wrong_role") ? 77 : MULCIBER_ROLE_SOLID;
  part.triangle_filaments = is(tool, "wrong_filament") ? missing_filament : NULL;
  if (is(tool, "wrong_role")) {
    return host->add_part(job, &part);
  }
  return host->replace_part(job, 0, &part);
}

static const MulciberTools tools = {sizeof(MulciberTools), run_tool};
static const MulciberExporter exporter = {sizeof(MulciberExporter), export_file};
static const MulciberImporter importer = {sizeof(MulciberImporter), probe, import_file};
static const MulciberPlugin plugin = {sizeof(MulciberPlugin),
                                      MULCIBER_INTERFACE_MAJOR,
                                      MULCIBER_INTERFACE_MINOR,
                                      &importer,
                                      &exporter,
                                      &tools};

const MulciberPlugin* mulciber_plugin_init(const MulciberHost* plugin_host) {
  host = plugin_host;
  return &plugin;
}
