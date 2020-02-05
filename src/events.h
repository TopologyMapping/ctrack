#ifndef __EVENTS_H__
#define __EVENTS_H__

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <assert.h>

#include "path.h"
#include "dlist.h"
#include "dtrack.h"

// ---------------- IPaths -------------- //
struct intersecting_path {
  uint32_t dst;
  uint8_t intersection_size;
  uint8_t *intersection_lcz;
  uint8_t *intersection_path;
};

struct intersecting_path* intersecting_path_create(uint32_t);
void intersecting_path_update(struct intersecting_path*, uint8_t, uint8_t);
void intersecting_path_destroy(void *data);
char* intersecting_path_str(void*);

// ---------------- Group -------------- //
struct group {
  struct intersecting_path ** ipaths;
  int size; // Group size
  int remap_pos; // Remap position
  uint8_t intersection_size;
  uint8_t *intersection;
};

struct group* group_create(uint8_t *, uint8_t);
void group_add_ipath(struct group*, struct intersecting_path*);
int group_compare(const void*, const void*);
void group_destroy(void*);
char* group_str(void*);

// ---------------- Event -------------- //
struct event {
  uint32_t dst;
  uint8_t *lcz;
  uint8_t lcz_size;
  int num_groups;
  struct group **groups;
  struct pavl_map *ipaths;
};

int event_get_ipath_group(struct event*, struct intersecting_path*);
void event_add_ipath(struct event*, struct intersecting_path*);
struct event* event_create(struct path_changes*, uint32_t dst);
struct intersecting_path* event_get_ipath(struct event*, struct path*, struct path*);
struct event* event_process(struct path*, struct path*, uint32_t, void *);
void event_destroy(void*);
void event_print(struct event*);

#endif
