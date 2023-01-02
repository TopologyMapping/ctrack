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
#include "log.h"

#define GROUP_STATUS_WAITING 1
#define GROUP_STATUS_AVAILABLE 0
#define MAX_UNSUCC_PROBES_SEQ 3
#define MIN_PROBES_SENT_PER_GROUP 3

#define PROBE_FOUND_CHANGE 1
#define PROBE_FOUND_NOCHANGE 0

// ---------------- IPaths -------------- //
struct ipath {
  uint32_t dst;
  uint8_t intersection_size;
  int16_t ttl_candidate;
  uint8_t flowid;
};

struct ipath* ipath_create(uint32_t dst, int16_t ttl_candidate, 
    uint8_t intersection_size, uint8_t flowid);
uint32_t ipath_get_dst(struct ipath*);
int16_t ipath_get_ttl_candidate(struct ipath*);
int16_t ipath_get_intersection_size(struct ipath*);
void ipath_destroy(void *data);

// ---------------- Group -------------- //
struct group {
  struct dlist *ipaths;
  uint8_t intersection_size;
  int probes_sent;
  int probes_succ;
  int unsucc_probes_since_succ;
  double change_prob;
  int probes_in_transit;
};

struct group* group_create(uint8_t intersection_size, 
    uint8_t lcz_size);
void group_add_ipath(struct group*, struct ipath*);
struct ipath* group_pop_ipath(struct group *group);
int group_available(struct group *group);
int group_size(struct group *group);
void group_destroy(void *data);

// // ---------------- Event -------------- //
struct event {
  struct dlist *groups;
  struct pavl_map *dst2group;
  uint8_t lcz_size;
  uint32_t dst;
  uint64_t id;
};

struct event* event_create(uint32_t dst, uint8_t lcz_size, uint64_t id);
void event_add_ipath(struct event *event, uint32_t dst, 
    uint8_t ttl_candidate, uint8_t intersection_size, uint8_t flowid);
struct ipath* event_pop_ipath(struct event *event);
void event_update(struct event *event, uint32_t dst, int status);
int event_is_done(struct event *event);
int event_id(struct event *event);
int event_num_groups(struct event *event);
void event_destroy(void *data);

#endif
