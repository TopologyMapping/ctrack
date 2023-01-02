#include "events.h"

#define EVENTS_MAX_WAITING_PROBES_PER_GROUP 10

/* ----------------  Intersecting path functions ----------------- */
struct ipath* ipath_create(uint32_t dst, int16_t ttl_candidate, 
    uint8_t intersection_size, uint8_t flowid){ 
  struct ipath *ipath = malloc(sizeof(struct ipath));
  ipath->dst = dst;
  ipath->ttl_candidate = ttl_candidate;
  ipath->intersection_size = intersection_size;
  ipath->flowid = flowid;
  return ipath;
} 

int16_t ipath_get_ttl_candidate(struct ipath *ipath){
  return ipath->ttl_candidate;
} 

int16_t ipath_get_intersection_size(struct ipath *ipath){
  return ipath->intersection_size;
} 

uint32_t ipath_get_dst(struct ipath *ipath){
  return ipath->dst;
} 

void ipath_destroy(void *data){ 
  struct ipath *ipath = (struct ipath*)data;
  free(ipath);
} 

/* ----------------  Group functions ----------------- */
struct group* group_create(uint8_t intersection_size, uint8_t lcz_size){ 

  assert(intersection_size <= lcz_size);

  struct group *group = malloc(sizeof(struct group));

  group->ipaths = dlist_create();
  group->intersection_size = intersection_size;
  group->probes_sent = 0;
  group->probes_succ = 0;
  group->probes_in_transit = 0;
  group->change_prob = (double)intersection_size/lcz_size;
  group->unsucc_probes_since_succ = 0;

  return group;
} 

void group_add_ipath(struct group* group, struct ipath* ipath){
  dlist_push_right(group->ipaths, ipath);
} 

struct ipath* group_pop_ipath(struct group *group){
  return dlist_pop_left(group->ipaths);
}

int group_available(struct group *group){
  return EVENTS_MAX_WAITING_PROBES_PER_GROUP - group->probes_in_transit;
}

int group_size(struct group *group){
  return dlist_size(group->ipaths);
}

void group_destroy(void *data){ 
  struct group *group = (struct group*)data;
  dlist_destroy(group->ipaths, ipath_destroy);
  free(group);
} 

int group_cmp_int(void *v1, void *v2, void *dummy){
  struct group *group = (struct group*) v1;
  uint8_t *target_size = (uint8_t*) v2;
  if(group->intersection_size == *target_size) return 0;
  return 1;
} 

/* ---------------- Event functions ----------------- */
struct event* event_create(uint32_t dst, uint8_t lcz_size, uint64_t id){
  struct event* event = malloc(sizeof(struct event));
  event->groups = dlist_create();
  event->dst2group = map_create(map_cmp_uint32, NULL, NULL);
  event->dst = dst;
  event->lcz_size = lcz_size;
  event->id = id;
  return event;
}

void event_add_ipath(struct event *event, uint32_t dst, 
    uint8_t ttl_candidate, uint8_t intersection_size, uint8_t flowid){
  
  if(map_find(event->dst2group, &dst, NULL)) return;

  struct ipath *ipath = ipath_create(dst, ttl_candidate, 
      intersection_size, flowid);
  struct group *group = dlist_search(event->groups, 
      &intersection_size, group_cmp_int, NULL);

  if(!group){
    group = group_create(intersection_size, event->lcz_size);
    dlist_push_right(event->groups, group);
  }

  map_assert_insert(event->dst2group, &ipath->dst, group);
  dlist_push_right(group->ipaths, ipath);
}

struct ipath* event_pop_ipath(struct event *event){

  int num_groups = dlist_size(event->groups);
  struct group *best_group = NULL;
  for(int i=0; i < num_groups; i++) {
    struct group *group = (struct group*) dlist_get_index(event->groups, i);
    assert(group != NULL);
    if(group_available(group) <= 0) continue;
    if(best_group == NULL || 
        (best_group->change_prob < group->change_prob)) 
      best_group = group;
  }

  if(best_group == NULL) return NULL;

  best_group->probes_in_transit++;
  return group_pop_ipath(best_group);
}

void event_update(struct event *event, uint32_t dst, int status){

  struct group *group = map_find(event->dst2group, &dst, NULL);
  map_delete(event->dst2group, &dst);

  group->probes_sent++;
  
  if(status == PROBE_FOUND_CHANGE){
    group->probes_succ++;
    group->unsucc_probes_since_succ = 0;
  } else {
    group->unsucc_probes_since_succ++;
  }

  group->probes_in_transit--;
  // group->change_prob = (double)group->probes_succ/group->probes_sent;

  if((group->unsucc_probes_since_succ > MAX_UNSUCC_PROBES_SEQ &&
          group->probes_sent > MIN_PROBES_SENT_PER_GROUP) || 
          !dlist_size(group->ipaths)) {
    struct group *group_from_list = (struct group*) dlist_find_remove(event->groups, 
        &group->intersection_size, group_cmp_int, NULL);
    assert(group == group_from_list);
    group_destroy(group);
  }
}

int event_is_done(struct event *event){
  return dlist_size(event->groups) == 0;
}

int event_num_groups(struct event *event){
  return dlist_size(event->groups);
}

int event_id(struct event *event){
  return event->id;
}

void event_destroy(void *data){
  struct event *event = (struct event*)data;
  map_destroy(event->dst2group, NULL);
  dlist_destroy(event->groups, group_destroy);
  free(event);
}