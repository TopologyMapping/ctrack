#include "events.h"
#include "cyc.h"

#define EVENTS_MAX_WAITING_PROBES_PER_GROUP 1

void event_set_group_done(struct event *ev, struct group *group);
int group_cmp_int(void *v1, void *v2, void *dummy);


/* ----------------  Intersecting path functions ----------------- */
struct ipath* ipath_create(uint32_t dst){ 
  struct ipath *ipath = malloc(sizeof(struct ipath));
  if(!ipath) return NULL;
  ipath->dst = dst;
  ipath->intersection_size = 0;
  return ipath;
}

void ipath_add_hop_to_ipath(struct ipath *ipath, uint8_t idx, 
    uint8_t flowid, uint8_t idx_event, uint32_t intersect_ip){
  if(ipath->intersection_size == MAX_LCZ_HOPS) return;
  uint8_t candidate_id = ipath->intersection_size;
  ipath->hops_ipath[candidate_id].idx = idx;
  ipath->hops_ipath[candidate_id].flowid = flowid;
  ipath->hops_ipath[candidate_id].idx_event = idx_event;
  ipath->hops_ipath[candidate_id].ip = intersect_ip;
  ipath->intersection_size++;
}

struct hop_ipath* ipath_get_ipath_hop_by_lcz_hop(struct ipath *ipath, 
    uint8_t idx_event){
  for(int i=0; i < ipath->intersection_size; i++){
    if(ipath->hops_ipath[i].idx_event == idx_event){
      return &ipath->hops_ipath[i];
    }
  }
  return NULL;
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
  if(!group) return NULL;

  group->ipaths = dlist_create();
  group->ipaths_done = dlist_create();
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
  dlist_destroy(group->ipaths_done, ipath_destroy);
  free(group);
} 

int group_cmp_int(void *v1, void *v2, void *dummy){
  struct group *group = (struct group*) v1;
  uint8_t *target_size = (uint8_t*) v2;
  if(group->intersection_size == *target_size) return 0;
  return 1;
} 

/* ---------------- Event functions ----------------- */
struct event* event_create(struct path *lcz_path, uint32_t dst, 
    int *lcz_hops_old, uint8_t lcz_size, uint64_t id, char *path_enq_time, 
    struct cyclic *fd){
  
  assert(lcz_size > 0);
  
  if(lcz_size >= MAX_LCZ_HOPS) lcz_size = MAX_LCZ_HOPS;

  struct event* event = malloc(sizeof(struct event));
  if(!event) return NULL;

  event->groups = dlist_create();
  event->groups_done = dlist_create();
  event->dst2group = map_create(map_cmp_uint32, NULL, NULL);
  event->dst = dst;
  event->lcz_size = lcz_size;
  event->id = id;
  event->pending_probes = 0;
  event->pending_remaps = 0;
  event->fd = fd;
  event->path_enq_time = strdup(path_enq_time);
  for(int i; i < lcz_size; i++){
    event->hops_lcz[i].idx = lcz_hops_old[i];
    event->hops_lcz[i].probes_sent = 0;
    struct pathhop *hop = path_get_pathhop(lcz_path, lcz_hops_old[i]);
    if(hop) event->hops_lcz[i].hopstr = pathhop_tostr(hop);
    else event->hops_lcz[i].hopstr = strdup("outbounds");
  }
  return event;
}

void event_add_ipath(struct event *event, struct ipath *ipath){
  
  // Ipath already in event
  if(map_find(event->dst2group, &ipath->dst, NULL)) return;

  struct group *group = dlist_search(event->groups, 
      &ipath->intersection_size, group_cmp_int, NULL);

  if(!group){
    group = group_create(ipath->intersection_size, event->lcz_size);
    if(!group) return;
    dlist_push_right(event->groups, group);
  }

  map_assert_insert(event->dst2group, &ipath->dst, group);
  group_add_ipath(group, ipath);
}

void event_set_group_done(struct event *event, struct group *group){
    if(event->fd) event_log_group(event, group);
    struct group *group_from_list = (struct group*) 
      dlist_find_remove(event->groups, &group->intersection_size, group_cmp_int, NULL);
    assert(group == group_from_list);
    dlist_push_right(event->groups_done, group);
}

void event_pop_ipath_info(struct event *event, uint32_t *dst, uint8_t *idx_ipath, 
    uint8_t *flowid){

  /* Finds a group with highest change_prob which does not have a probe in transit */
  int num_groups = dlist_size(event->groups);
  struct group *best_group = NULL;
  for(int i=0; i < num_groups; i++) {
    struct group *group = (struct group*) dlist_get_index(event->groups, i);
    assert(group != NULL);
    if(group_available(group) <= 0) continue;
    if(best_group == NULL || (best_group->change_prob < group->change_prob)) 
      best_group = group;
  }
  if(best_group == NULL){
    *dst = UINT32_MAX; 
    return;
  }

  /* Finds an ipath that intersects a lcz hop that has not reach MAX_PROBES */
  struct hop_ipath *hi;
  struct ipath *ipath;
  do {
    ipath = group_pop_ipath(best_group);
    dlist_push_right(best_group->ipaths_done, ipath);
    hi = NULL;
    for(int i=0; i < event->lcz_size; i++){ // i=1 skips branch
      if(event->hops_lcz[i].probes_sent >= MAX_PROBES_PER_HOP) break; 
      hi = ipath_get_ipath_hop_by_lcz_hop(ipath, event->hops_lcz[i].idx);
      if(hi){ // Found a candidate
        event->hops_lcz[i].probes_sent++;
        break;
      }
    }
  } while(!hi && group_size(best_group));

  /* No ipath was found for best_group! */
  if(!group_size(best_group) && !hi){
    event_set_group_done(event, best_group);
    *dst = UINT32_MAX; 
    return;
  }

  best_group->probes_in_transit++;
  event->pending_probes++;
  
  *dst = ipath->dst;
  *idx_ipath = hi->idx; 
  *flowid = hi->flowid;
}

void event_update(struct event *event, uint32_t dst, int status){

  struct group *group = map_find(event->dst2group, &dst, NULL);
  assert(group != NULL);
  map_delete(event->dst2group, &dst);

  group->probes_sent++;
  group->probes_in_transit--;
  if(status == PROBE_FOUND_CHANGE){
    group->probes_succ++;
    group->unsucc_probes_since_succ = 0;
  } else {
    group->unsucc_probes_since_succ++;
  }
  group->change_prob = (double)group->probes_succ/group->probes_sent;
  
  if((group->unsucc_probes_since_succ >= MAX_UNSUCC_PROBES_SEQ &&
      group->probes_sent >= MIN_PROBES_SENT_PER_GROUP) || 
      !group_size(group)) 
    event_set_group_done(event, group);

  event->pending_probes--;
}

int event_id(struct event *event){
  return event->id;
}

int event_is_done(struct event *event){
  if(!event->pending_probes && !dlist_size(event->groups)) 
    return 1;
  return 0;
}

int event_num_groups(struct event *event){
  return dlist_size(event->groups);
}

struct group* event_get_group(struct event *event, int index){
  return (struct group*) dlist_get_index(event->groups, index);
}

void event_inc_remap(struct event *event){
  event->pending_remaps++;
}

void event_dec_remap(struct event *event){
  event->pending_remaps--;
}

void event_log_ipath(struct event *ev, struct ipath* ipath, int is_queued){

	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &ipath->dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';

  char outstr[MAX_CHAR_LOG_LINE], tempstr[MAX_CHAR_LOG_LINE];
  outstr[0] = '\0'; 

  if(is_queued)
    snprintf(outstr, MAX_CHAR_LOG_LINE, "ipath status=Q eventid=%" PRIu64 " intersection_size=%d dst=%s", 
        ev->id, ipath->intersection_size, addr);
  else
    snprintf(outstr, MAX_CHAR_LOG_LINE, "ipath status=A eventid=%" PRIu64 " intersection_size=%d dst=%s",
        ev->id, ipath->intersection_size, addr);

  char ip_str[INET_ADDRSTRLEN] = "0.0.0.0";
  for(int i=0; i < ipath->intersection_size; i++){
    struct hop_ipath *hi = &ipath->hops_ipath[i];
    inet_ntop(AF_INET, &hi->ip, ip_str, INET_ADDRSTRLEN);
    snprintf(tempstr, MAX_CHAR_LOG_LINE, "%s hop=%d|flowid=%d|hopev=%d|ip=%s", 
        outstr, hi->idx, hi->flowid, hi->idx_event, ip_str);
    snprintf(outstr, MAX_CHAR_LOG_LINE, "%s", tempstr);   
  }
  snprintf(tempstr, MAX_CHAR_LOG_LINE, "%s\n", outstr);
  snprintf(outstr, MAX_CHAR_LOG_LINE, "%s", tempstr);
  cyc_printf(ev->fd, outstr);
}

void event_log_group(struct event *ev, struct group* group){
  int num_ipaths_not_probed = group_size(group);
  int num_ipaths_probed = dlist_size(group->ipaths_done);
  int num_probes_sent = group->probes_sent;
  int num_changes_verified = group->probes_succ;
  int num_nochanges_since_last_change = group->unsucc_probes_since_succ;
  int intersection_size = group->intersection_size;
  double change_prob = group->change_prob;

  cyc_printf(ev->fd, "group eventid=%" PRIu64 " intersection_size=%d "
      "num_ipaths=%d ipaths_probed=%d num_probes_sent=%d num_changes_verified=%d "
      "num_nochanges_since_last_change=%d change_prob=%.2f\n", ev->id,
      intersection_size, num_ipaths_not_probed + num_ipaths_probed, num_ipaths_probed, 
        num_probes_sent, num_changes_verified, num_nochanges_since_last_change, change_prob);
}

void event_log(struct event *ev, char* time){
  
	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &ev->dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';

  char outstr[MAX_CHAR_LOG_LINE], tempstr[MAX_CHAR_LOG_LINE];
  outstr[0] = '\0'; 

  sprintf(outstr, "event eventid=%" PRIu64 " lcz_size=%d dst=%s log_time=%s "
      "path_enq_time=%s num_groups=%d pending_probes=%d", ev->id, ev->lcz_size, 
      addr, time, ev->path_enq_time, dlist_size(ev->groups) + 
      dlist_size(ev->groups_done), ev->pending_probes);

  for(int i=0; i < ev->lcz_size; i++){
    struct hop_lcz *hl = &ev->hops_lcz[i];
    snprintf(tempstr, MAX_CHAR_LOG_LINE, "%s hop=%d|%d|%s", outstr, 
        hl->idx, hl->probes_sent, hl->hopstr); 
    snprintf(outstr, MAX_CHAR_LOG_LINE, "%s", tempstr);
  }
  snprintf(tempstr, MAX_CHAR_LOG_LINE, "%s\n", outstr);
  snprintf(outstr, MAX_CHAR_LOG_LINE, "%s", tempstr);
  cyc_printf(ev->fd, outstr);
}

void event_log_error(struct cyclic *fd, char *error){
  char outstr[MAX_CHAR_LOG_LINE];
  snprintf(outstr, MAX_CHAR_LOG_LINE, "error %s", error);
  cyc_printf(fd, outstr);
}

void event_destroy(void *data){
  struct event *event = (struct event*)data;
  //event_log(event);
  map_destroy(event->dst2group, NULL);
  dlist_destroy(event->groups, group_destroy);
  dlist_destroy(event->groups_done, group_destroy);
  free(event->path_enq_time);
  for(int i; i < event->lcz_size; i++) 
    free(event->hops_lcz[i].hopstr);
  free(event);
}
