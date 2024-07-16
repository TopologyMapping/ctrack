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

#define MAX_LCZ_HOPS 32
#define MAX_PROBES_PER_HOP 30
#define MAX_UNSUCC_PROBES_SEQ 3
#define MIN_PROBES_SENT_PER_GROUP 3
#define MAX_CHAR_LOG_LINE 65535

#define PROBE_FOUND_CHANGE 1
#define PROBE_FOUND_NOCHANGE 0
#define IPATH_ALREADY_QUEUED 1
#define IPATH_NOT_QUEUED 0

#define DST_NOT_INTERSECT 0
#define DST_INTERSECT 1


// ---------------- IPaths -------------- //
struct hop_ipath{
  uint8_t idx_event;
  struct pathhop *hop;
};

struct ipath {
  uint32_t dst;
  uint8_t intersection_size;
  uint32_t signature;
  struct hop_ipath hops_ipath[MAX_LCZ_HOPS];
};

struct ipath* ipath_create(uint32_t dst);
void ipath_add_hop_to_ipath(struct ipath *ipath, uint8_t ttl_lcz, 
    struct pathhop *hop);
int16_t ipath_get_intersection_size(struct ipath*);
struct hop_ipath* ipath_get_ipath_hop_by_lcz_hop(struct ipath *ipath, 
    uint8_t idx_event);
uint32_t ipath_get_dst(struct ipath *ipath);
void ipath_destroy(void *data);

// ---------------- Group -------------- //
struct group {
  struct dlist *ipaths;
  struct dlist *ipaths_verified;
  uint32_t signature;
  uint8_t intersection_size;
  int probes_sent;
  int set_verified;
  int changes_verified;
  int unsucc_probes_since_succ;
  double change_prob;
  int probes_in_transit;
  uint32_t num_newpaths;
};

struct group* group_create(uint32_t signature, uint8_t intersection_size,
   uint8_t lcz_size);
void group_add_ipath(struct group*, struct ipath*);
struct ipath* group_pop_ipath(struct group *group);
int group_available(struct group *group);
int group_size(struct group *group);
void group_destroy(void *data);

// // ---------------- Event -------------- //
struct hop_lcz {
  int probes_sent;
  struct pathhop *hop;
};

struct probe_info{
  uint32_t dst;
  uint8_t ttl;
  uint8_t flowid;
};

struct event {
  struct dlist *groups;
  struct dlist *groups_verified;
  struct pavl_map *dst2group;
  struct pavl_map *verified_dst2group;
  struct pavl_map *dst2ipath;
  struct pavl_map *pending_remaps;
  uint32_t lcz_size;
  uint32_t dst;
  uint64_t id;
  int pending_probes;
  struct hop_lcz hops_lcz[MAX_LCZ_HOPS];
  struct cyclic *fd;
  char *path_enq_time;
};

struct event* event_create(struct path *lcz_path, uint32_t dst, 
    int *lcz_hops_old, uint8_t lcz_size, uint64_t id, char *path_enq_time, 
    struct cyclic *fd);
void event_probe_cb(uint32_t dst, uint8_t ttl, uint8_t flowid,
		uint32_t answer_ip, void *vtrack, char *triggertime, uint64_t id);
void * event_thread(void *vtrack);
void ev_add_ipath_info(struct event *event, uint32_t dst,
    uint8_t lcz_ttl, struct pathhop *hop);
void event_create_groups(struct event *event);
struct probe_info event_pop_ipath_info(struct event *event);
int event_ipath_contains_ip(struct event *event, uint32_t dst, uint32_t ip);
void event_update(struct event *event, uint32_t dst, int status);
uint64_t event_id(struct event *event);
int event_ipath_check_change(struct event *event, uint32_t dst, int ttl, uint32_t ip);
char *event_ipath_hopstr(struct event *event, uint32_t dst, int ttl);
int event_is_verified(struct event *event);
int event_num_groups(struct event *event);
struct group* event_get_group(struct event *event, int index);
int event_has_dst(struct event *event, uint32_t dst);
int event_set_ipath_verified(struct event *event, uint32_t dst);
int event_check_dst(struct event *event, uint32_t dst, int idx);
void event_add_remap(struct event *event, uint32_t dst);
void event_delete_remap(struct event *event, uint32_t dst);
int event_is_pending_remap(struct event *event);
void event_newpath(struct event *event, uint32_t dst);
int event_is_equal(struct event *ev1, struct event *ev2);
void event_destroy(void *data);

/*logs*/
void event_log_init(struct event *ev);
void event_log_repeated(struct event *ev);
void event_log_end(struct event *ev);
void event_log_pending_remap(struct event *ev);
void event_log_asn_info(uint32_t ev, int branch_asn, float percentage, 
    int branch_ttl, struct cyclic *fd);

#endif