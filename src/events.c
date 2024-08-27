#include "events.h"
#include "cyc.h"

#define EVENTS_MAX_WAITING_PROBES_PER_GROUP 1

void event_log_remap(struct event *ev, uint32_t dst_ipath);
void event_log_ipath_pop(struct event *ev, struct ipath* ipath, char *action, 
    int idx, int flowid);
void event_log_ipath(struct event *ev, struct ipath* ipath, char *action);
void event_log_group(struct event *ev, struct group* group);
void event_set_group_done(struct event *ev, struct group *group);

int group_cmp_int(void *v1, void *v2, void *dummy);
int ipath_cmp_int(void *v1, void *v2, void *dummy);

int event_probe(struct dtrack *dt);

static char * event_ident_str(void);
/* ----------------  Intersecting path functions ----------------- */
struct ipath* ipath_create(uint32_t dst)
{ 
  struct ipath *ipath = malloc(sizeof(struct ipath));
  if(!ipath) return NULL;
  ipath->dst = dst;
  ipath->intersection_size = 0;
  ipath->signature = 0;
  return ipath;
}

void ipath_add_hop_to_ipath(struct ipath *ipath, uint8_t ttl_lcz, 
    struct pathhop *hop)
{
  if(ipath->intersection_size == MAX_LCZ_HOPS) return;

  // Check if the hop is already in the ipath
  unsigned int intersection = 1 << (ttl_lcz-1);
  if(intersection & ipath->signature) return;

  ipath->hops_ipath[ipath->intersection_size].hop = pathhop_create_copy(hop);
  ipath->hops_ipath[ipath->intersection_size].idx_event = ttl_lcz;
  ipath->intersection_size++;
  ipath->signature |= intersection;
}

struct hop_ipath* ipath_get_ipath_hop_by_lcz_hop(struct ipath *ipath, 
    uint8_t idx_event)
{
  for(int i=0; i < ipath->intersection_size; i++){
    if(ipath->hops_ipath[i].idx_event == idx_event){
      return &ipath->hops_ipath[i];
    }
  }
  return NULL;
} 

int ipath_check_ttl(struct ipath *ipath, uint8_t ttl)
{
  for(int i=0; i < ipath->intersection_size; i++){
    struct hop_ipath ihop = ipath->hops_ipath[i];
    if(pathhop_ttl(ihop.hop) == ttl){
      return 1;
    }
  }
  return 0;
} 

int16_t ipath_get_intersection_size(struct ipath *ipath)
{
  return ipath->intersection_size;
} 

uint32_t ipath_get_dst(struct ipath *ipath)
{
  return ipath->dst;
} 

void ipath_destroy(void *data)
{ 
  struct ipath *ipath = (struct ipath*)data;
  for(int i=0; i < ipath->intersection_size; i++){
    pathhop_destroy(ipath->hops_ipath[i].hop);
  }
  free(ipath);
} 

int ipath_cmp_int(void *v1, void *v2, void *dummy)
{
  struct ipath *ipath = (struct ipath*) v1;
  uint32_t *dst = (uint32_t*) v2;
  if(ipath->dst == *dst) return 0;
  return 1;
} 

/* ----------------  Group functions ----------------- */
struct group* group_create(uint32_t signature, uint8_t intersection_size, 
    uint8_t lcz_size)
{ 

  assert(intersection_size <= lcz_size);

  struct group *group = malloc(sizeof(struct group));
  if(!group) return NULL;

  group->ipaths = dlist_create();
  group->ipaths_verified = dlist_create();
  group->signature = signature;
  group->intersection_size = intersection_size;
  group->probes_sent = 0;
  group->set_verified = 0;
  group->changes_verified = 0;
  group->probes_in_transit = 0;
  group->num_newpaths = 0;
  group->change_prob = (double)intersection_size/lcz_size;
  group->unsucc_probes_since_succ = 0;

  return group;
} 

void group_add_ipath(struct group* group, struct ipath* ipath)
{
  dlist_push_right(group->ipaths, ipath);
} 

struct ipath* group_pop_ipath(struct group *group)
{
  return dlist_pop_left(group->ipaths);
}

int group_size(struct group *group)
{
  return dlist_size(group->ipaths) + dlist_size(group->ipaths_verified);
}

int group_available(struct group *group)
{
  int probes_remaining = EVENTS_MAX_WAITING_PROBES_PER_GROUP - group->probes_in_transit;
  if(probes_remaining <= 0 || !dlist_size(group->ipaths)) return 0;
  return 1;
}

int group_intersects_hop(struct group *group, uint8_t idx_event)
{
  unsigned int mask = 1 << (idx_event-1);
  if(group->signature & mask) return 1;
  return 0;
}

void group_destroy(void *data)
{ 
  struct group *group = (struct group*)data;
  dlist_destroy(group->ipaths, ipath_destroy);
  dlist_destroy(group->ipaths_verified, ipath_destroy);
  free(group);
} 

int group_cmp_int(void *v1, void *v2, void *dummy)
{
  struct group *group = (struct group*) v1;
  uint32_t *target_signature = (uint32_t*) v2;
  if(group->signature == *target_signature) return 0;
  return 1;
} 

/* ---------------- Event functions ----------------- */
struct event* event_create(struct path *lcz_path, uint32_t dst, 
    int *lcz_hops_old, uint8_t lcz_size, uint64_t id, char *path_enq_time, 
    struct cyclic *fd)
{
  
  assert(lcz_size > 0);
  
  if(lcz_size >= MAX_LCZ_HOPS) lcz_size = MAX_LCZ_HOPS;

  struct event* event = malloc(sizeof(struct event));
  if(!event) return NULL;

  event->groups = dlist_create();
  event->groups_verified = dlist_create();
  event->dst2group = map_create(map_cmp_uint32, NULL, NULL);
  event->verified_dst2group = map_create(map_cmp_uint32, NULL, NULL);
  event->dst2ipath = map_create(map_cmp_uint32, NULL, NULL);
  event->pending_remaps = map_create(map_cmp_uint32, NULL, NULL);
  event->dst = dst;
  event->lcz_size = lcz_size;
  event->id = id;
  event->pending_probes = 0;
  event->fd = fd;
  event->path_enq_time = strdup(path_enq_time);
  for(int i=0; i < lcz_size; i++){
    // event->hops_lcz[i].idx = lcz_hops_old[i];
    event->hops_lcz[i].probes_sent = 0;
    struct pathhop *hop = path_get_pathhop(lcz_path, lcz_hops_old[i]);
    if(hop) {
      assert(lcz_hops_old[i] == pathhop_ttl(hop));
      event->hops_lcz[i].hop = pathhop_create_copy(hop);
    } else {
      char *star = "255.255.255.255:0:0.00,0.00,0.00,0.00:";
      event->hops_lcz[i].hop = pathhop_create_str(star, (struct timespec){0,0}, 
          lcz_hops_old[i]);
    }
  }
  return event;
}

void * event_thread(void *vtrack){
  struct dtrack *dt = (struct dtrack *)vtrack;
  pthread_mutex_lock(&dt->mutex);
  while(!(dt->flags & DTRACK_FLAG_STOP)){

    dt->routing_event_curr = dlist_pop_left(dt->routing_event_waiting);
    while(dt->routing_event_curr){

      /* Send all probes possible for an event */
      logd(LOG_INFO, "%s: wait1\n", __func__);
      while(event_probe(dt)) dt->ev_pending_probes++;

      if(dt->ev_pending_probes){
        logd(LOG_INFO, "%s: wait2\n", __func__);
        pthread_cond_wait(&dt->cond_evprobe, &dt->mutex);
        logd(LOG_INFO, "%s: woke1\n", __func__);
      }

      /* Check if the routing event is done */
      if(!event_is_verified(dt->routing_event_curr)) continue;

      logd(LOG_INFO, "%s: event verified\n", __func__);

      /* If the event is done, log it and get the next one. Although,
        if the event is waiting for remaps, we move it to a queue in
        order to wait it to finish. Otherwise, we just destrou the event. */
      if(event_is_pending_remap(dt->routing_event_curr)){
        event_log_pending_remap(dt->routing_event_curr);
        dlist_push_right(dt->routing_event_remapping,
          dt->routing_event_curr);
      } else {
        event_log_end(dt->routing_event_curr);
        event_destroy(dt->routing_event_curr);
      }
      dt->routing_event_curr = dlist_pop_left(dt->routing_event_waiting);
      if(!dt->routing_event_curr) assert(dlist_size(dt->routing_event_waiting) == 0);
    }
    assert(dlist_size(dt->routing_event_waiting) == 0);
    pthread_cond_signal(&dt->cond_dtrack);
    pthread_cond_wait(&dt->cond_events, &dt->mutex);
    logd(LOG_INFO, "%s: woke2\n", __func__);
  }
}

void event_probe_cb(uint32_t dst, uint8_t ttl, uint8_t flowid, /*{{{*/
		uint32_t answer_ip, void *vtrack, char *triggertime, uint64_t id){
	struct dtrack *dt = (struct dtrack *)vtrack;
	ttl -= dt->initial_ttl; /* arrays start counting from zero, routers at 1 */

  /* Routing events are sequential, thus all probes must return
	before DTrack go to the next routing event.	*/
	assert(id == event_id(dt->routing_event_curr));

	char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &(dst), dst_str, INET_ADDRSTRLEN);

	logd(LOG_INFO, "%s: locking\n", __func__);
	pthread_mutex_lock(&dt->mutex);

	struct path *p = map_find(dt->dst2path, &dst, NULL);
	if(!p) goto out_nopath;

	char answer_ipstr[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &answer_ip, answer_ipstr, INET_ADDRSTRLEN);

	int status = DTRACK_PROBE_STATUS_MATCH;
	int changed = event_ipath_check_change(dt->routing_event_curr, 
      dst, ttl, answer_ip);

  if(changed){
    status = DTRACK_PROBE_STATUS_CHANGE;
    char *hopstr = event_ipath_hopstr(dt->routing_event_curr, dst, ttl);
    logd(LOG_INFO, "%s: routing event %d: %s (%d) changed from %s to %s\n",
      __func__, event_id(dt->routing_event_curr), dst_str, ttl,
      hopstr, answer_ipstr);
    free(hopstr);
	}

	dtrack_store_probe(dt, p, ttl + dt->initial_ttl, flowid, answer_ip,
			status, triggertime, id);
	dt->ev_pending_probes--;

	event_update(dt->routing_event_curr, dst, status);

	// Verification probe did not find any changes. */
	if(status == DTRACK_PROBE_STATUS_MATCH) {
    pthread_cond_signal(&dt->cond_evprobe);
		pthread_mutex_unlock(&dt->mutex);
		return;
	}

	// Log if verification probe discovered a change that dtrack missed!
	if(!map_find(dt->retrace_all, &dst, NULL)){
    assert(id != NO_ROUTING_EVENT);
		logd(LOG_INFO, "%s: newpath found for: %s (%d) id=%"PRIu64"\n", __func__, dst_str,
			map_count(dt->retrace_all), id);
		event_newpath(dt->routing_event_curr, dst);
	}

  // If the path is already updated, do not enqueue it again. 
	if(!path_check_change(p, ttl, flowid, answer_ip)){
    logd(LOG_INFO, "%s: path already updated\n", __func__);
    pthread_cond_signal(&dt->cond_evprobe);
		pthread_mutex_unlock(&dt->mutex);
		return;	
	}
	
  logd(LOG_INFO, "%s: enqueueing ipath\n", __func__);
	char *timestr = event_ident_str();
	dtrack_retrace_enqueue(dt, dt->tools, dst, 
    ttl + dt->initial_ttl, timestr, id);
	free(timestr);
	
	/* Priorize remappings from routing events */
	struct probereq *req = map_find(dt->retrace_all, &dst, NULL);
	assert(req);
	event_add_remap(dt->routing_event_curr, req->dst);

	// if(!map_find(dt->retrace_curr, &dst, NULL)){
  //   logd(LOG_INFO, "%s: priorizing ipath\n", __func__);
	// 	req = dlist_find_remove(dt->retrace_fifo, req,
	// 			prober_request_cmp_dst, NULL);
	// 	assert(req && status == DTRACK_PROBE_STATUS_CHANGE);
	// 	req->routing_event_id = id;
	// 	dlist_push_right(dt->retrace_fifo_events, req);
	// }

	logd(LOG_INFO, "%s: unlocking\n", __func__);
  pthread_cond_signal(&dt->cond_evprobe);
	pthread_mutex_unlock(&dt->mutex);
	return;

	char addr[INET_ADDRSTRLEN] = "0.0.0.0";
	out_nopath:
	inet_ntop(AF_INET, &dst, addr, INET_ADDRSTRLEN);
	logd(LOG_DEBUG, "%s: probe to untracked dst %s\n", __func__, addr);
  pthread_cond_signal(&dt->cond_evprobe);
	pthread_mutex_unlock(&dt->mutex);
	return;
}

int event_probe(struct dtrack *dt){

  struct event *ev = dt->routing_event_curr;
	struct probe_info info = event_pop_ipath_info(ev);

	char dst_ipath[INET_ADDRSTRLEN] = "0.0.0.0";
	inet_ntop(AF_INET, &(info.dst), dst_ipath, INET_ADDRSTRLEN);

	if(info.dst == UINT32_MAX) return 0;

	char *timestr = event_ident_str();
	logd(LOG_INFO, "%s: ev (id=%"PRIu64") %s pop %s\n", __func__,
		event_id(ev), dst_ipath, timestr);

	logd(LOG_INFO, "%s: ev (id=%"PRIu64") %s prob %s\n", __func__,
		event_id(ev), dst_ipath, timestr);

	prober_probe(dt->prober, info.dst, info.ttl + dt->initial_ttl,
			info.flowid, timestr, event_id(ev));
	free(timestr);

	return 1;
}

void ev_add_ipath_info(struct event *event, uint32_t dst,
    uint8_t lcz_ttl, struct pathhop *hop)
{
  
  struct ipath *ipath = map_find(event->dst2ipath, &dst, NULL);
  if(ipath){
    ipath_add_hop_to_ipath(ipath, lcz_ttl, hop);	
    return;
  } 
  ipath = ipath_create(dst);
  ipath_add_hop_to_ipath(ipath, lcz_ttl, hop);	
  map_assert_insert(event->dst2ipath, &ipath->dst, ipath);
}

void event_create_groups(struct event *event)
{

  struct pavl_map_trav trav;
  struct ipath *ipath = map_t_first(&trav, event->dst2ipath, NULL);

  for(; ipath; ipath = map_t_next(&trav, NULL)) {
    struct group *group = dlist_search(event->groups, 
        &ipath->signature, group_cmp_int, NULL);

    if(!group){
      group = group_create(ipath->signature, ipath->intersection_size, 
          event->lcz_size);
      if(!group) return;
      dlist_push_right(event->groups, group);
    }
    map_assert_insert(event->dst2group, &ipath->dst, group);
    group_add_ipath(group, ipath);
  }
}

void event_set_group_verified(struct event *event, struct group *group)
{
    if(event->fd) event_log_group(event, group);
    struct group *group_from_list = (struct group*) dlist_find_remove(event->groups, 
      &group->signature, group_cmp_int, NULL);
    assert(group == group_from_list);
    dlist_push_right(event->groups_verified, group);
}

struct probe_info event_pop_ipath_info(struct event *event)
{
  /* Finds a group with highest change_prob which does not have a probe in transit */
  int num_groups = dlist_size(event->groups);
  struct group *best_group = NULL;
  struct probe_info pi;

  for(int i=0; i < num_groups; i++) {
    struct group *group = (struct group*) dlist_get_index(event->groups, i);
    assert(group != NULL);
    if(!group_available(group)) continue;
    if(best_group == NULL || (best_group->change_prob < group->change_prob)) 
      best_group = group;
  }
  if(best_group == NULL){
    pi.dst = UINT32_MAX; 
    return pi;
  }
  assert(dlist_size(best_group->ipaths) >= 1);

  /* Finds an ipath that intersects a lcz hop that has not reach MAX_PROBES */
  struct hop_ipath *hopi_best = NULL;
  int hop_best_idx = -1;
  struct ipath *ipath;
  struct iface *iface_best; 
  for(int i=1; i < event->lcz_size; i++){ // i=1 skips branch
    // Verifies if the LCZ Hop reached the maximum number of probes
    if(event->hops_lcz[i].probes_sent >= MAX_PROBES_PER_HOP) {
      continue;
    }
    // Verifies if the LCZ Hop intersects the best_group
    if(group_intersects_hop(best_group, pathhop_ttl(event->hops_lcz[i].hop))){
      ipath = group_pop_ipath(best_group);
      hopi_best = ipath_get_ipath_hop_by_lcz_hop(ipath, pathhop_ttl(event->hops_lcz[i].hop));
      assert(hopi_best);
      dlist_push_right(best_group->ipaths_verified, ipath);
      iface_best = pathhop_get_iface(hopi_best->hop, 0);
      hop_best_idx = i;
      break;
    }
  }

  // No ipath was found for best_group!
  if(!hopi_best){
    // Push all ipaths to verified list as they will not be probed
    // because they do not intersect with the lcz hops that have not reached
    // the maximum number of probes
    do {
      struct ipath *ipath_not_probed = group_pop_ipath(best_group);
      event_log_ipath_pop(event, ipath_not_probed, "not_probed", -1, -1);
      dlist_push_right(best_group->ipaths_verified, ipath_not_probed);      
    } while(dlist_size(best_group->ipaths));
    // Set group as verified
    event_set_group_verified(event, best_group);
    pi.dst = UINT32_MAX; 
    return pi;    
  }
  int ttl_best = iface_ttl(iface_best);
  int flowid_best = iface_random_flowid(iface_best);
  event_log_ipath_pop(event, ipath, "probed", ttl_best, flowid_best);
  
  event->hops_lcz[hop_best_idx].probes_sent++;

  best_group->probes_in_transit++;
  event->pending_probes++;
  
  pi.dst = ipath->dst;
  pi.flowid = flowid_best; 
  pi.ttl = ttl_best;

  return pi;
}

int event_ipath_check_change(struct event *event, uint32_t dst, int ttl, uint32_t ip)
{
  if(ip == UINT32_MAX) return 0; // We consider stars as no change
  struct ipath *ipath = map_find(event->dst2ipath, &dst, NULL);
  assert(ipath != NULL);
  // if(!ipath) return 0;
  for(int i=0; i < ipath->intersection_size; i++){
    if(pathhop_ttl(ipath->hops_ipath[i].hop) != ttl) continue;
    if(pathhop_contains_ip(ipath->hops_ipath[i].hop, ip)) return 0;
  }
  return 1;
}

char* event_ipath_hopstr(struct event *event, uint32_t dst, int ttl)
{
  struct ipath *ipath = map_find(event->dst2ipath, &dst, NULL);
  if(!ipath) return strdup("NULL");
  for(int i=0; i < ipath->intersection_size; i++){
    if(pathhop_ttl(ipath->hops_ipath[i].hop) == ttl){
      return pathhop_tostr_short(ipath->hops_ipath[i].hop);
    }
  }
  return strdup("NULL");
}


int event_set_ipath_verified(struct event *event, uint32_t dst)
{
  struct group *group = map_find(event->dst2group, &dst, NULL);
  if(!group) return 0;
  assert(map_find(event->dst2ipath, &dst, NULL));
  struct ipath *ipath = dlist_find_remove(group->ipaths, 
      &dst, ipath_cmp_int, NULL);
  if(!ipath) return 0;
  dlist_push_right(group->ipaths_verified, ipath);
  group->probes_in_transit++;
  group->set_verified++;
  event->pending_probes++;
  event_log_ipath_pop(event, ipath, "set_verified", -1, -1);
  return 1;
}

int event_has_dst(struct event *event, uint32_t dst)
{
  struct ipath *ipath = map_find(event->dst2ipath, &dst, NULL);
  if(!ipath) return 0;
  return 1;
}

int event_check_dst(struct event *event, uint32_t dst, int idx)
{ 
  struct ipath *ipath = map_find(event->dst2ipath, &dst, NULL);
  if(!ipath_check_ttl(ipath, idx)) return DST_NOT_INTERSECT;
  return DST_INTERSECT;
}

void event_update(struct event *event, uint32_t dst, int status)
{
  struct group *group = map_find(event->dst2group, &dst, NULL);
  /* It may happen when dtrack updates the event when a verification
     probe is sent. */
  if(group == NULL){
    /* It checks if dtrack is operating a valid dst in the event. 
       Otherwise, group==NULL is caused by something else.*/
    assert(map_find(event->verified_dst2group, &dst, NULL));
    return;
  }
  map_delete(event->dst2group, &dst);
  struct ipath *ipath = map_find(event->dst2ipath, &dst, NULL);
  map_assert_insert(event->verified_dst2group, &ipath->dst, group);

  group->probes_sent++;
  group->probes_in_transit--;
  if(status == PROBE_FOUND_CHANGE){
    event_log_ipath(event, ipath, "change");
    group->changes_verified++;
    group->unsucc_probes_since_succ = 0;
  } else {
    event_log_ipath(event, ipath, "nochange");
    group->unsucc_probes_since_succ++;
  }
  group->change_prob = (double)group->changes_verified/group->probes_sent;
  
  //if((group->unsucc_probes_since_succ >= MAX_UNSUCC_PROBES_SEQ &&
  //     group->probes_sent >= MIN_PROBES_SENT_PER_GROUP) || 
  //     !dlist_size(group->ipaths)) {
  if(!dlist_size(group->ipaths)) {
    event_set_group_verified(event, group);
  }
  
  event->pending_probes--;
}

uint64_t event_id(struct event *event)
{
  return event->id;
}

int event_is_verified(struct event *event)
{
  if(!event->pending_probes && !dlist_size(event->groups)) 
    return 1;
  return 0;
}

int event_is_pending_remap(struct event *event)
{
  if(map_count(event->pending_remaps)) return 1; 
  return 0;
}

int event_num_groups(struct event *event)
{
  return dlist_size(event->groups);
}

void event_newpath(struct event *ev, uint32_t dst)
{
  struct group *group = map_find(ev->dst2group, &dst, NULL);
  /* Same that happens with event update: a verification probe may
     arrive after dtrack set an ipath as verified */
  if(group == NULL){
    group = map_find(ev->verified_dst2group, &dst, NULL);
    assert(group != NULL);
  }
  group->num_newpaths++;
}

struct group* event_get_group(struct event *event, int index)
{
  return (struct group*) dlist_get_index(event->groups, index);
}

void event_add_remap(struct event *event, uint32_t dst)
{
  struct ipath *ipath = map_find(event->dst2ipath, &dst, NULL);
  if(!ipath) return;
  map_assert_insert(event->pending_remaps, &(ipath->dst), ipath);
}

void event_delete_remap(struct event *event, uint32_t dst)
{
  if(!map_find(event->pending_remaps, &dst, NULL)) return;
  map_assert_delete(event->pending_remaps, &dst);
  event_log_remap(event, dst);
}

int event_is_equal(struct event *ev1, struct event *ev2){
  if(ev1->lcz_size != ev2->lcz_size) return 0;

  uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
		PATH_DIFF_FLAG_FILL_MISSING ;

  for(int i=0; i < ev1->lcz_size; i++){
    if(pathhop_eq(ev1->hops_lcz[i].hop, ev2->hops_lcz[i].hop, flags) == 0) 
      return 0;
  }
  return 1;
}

/* ---------------- log functions ----------------- */
void event_log_ipath_pop(struct event *ev, struct ipath* ipath, char *action,
  int idx, int flowid)
{
  
  if(!ev->fd) return;

	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &ipath->dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';

  char outstr[MAX_CHAR_LOG_LINE];
  outstr[0] = '\0'; 

  char *timestr = event_ident_str();
  snprintf(outstr, MAX_CHAR_LOG_LINE, "ipath eventid=%" PRIu64 " dst=%s "
    "log_time=%s sign=%u idx=%d flowid=%d log_type=%s\n", 
    ev->id, addr, timestr, ipath->signature, idx, flowid, action);
  free(timestr);

  cyc_printf(ev->fd, outstr);
}

void event_log_ipath(struct event *ev, struct ipath* ipath, char *action)
{
  
  if(!ev->fd) return;

	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &ipath->dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';

  char outstr[MAX_CHAR_LOG_LINE];
  outstr[0] = '\0'; 

  char *timestr = event_ident_str();
  snprintf(outstr, MAX_CHAR_LOG_LINE, "ipath eventid=%" PRIu64 " dst=%s "
    "log_time=%s sign=%u log_type=%s\n", 
    ev->id, addr, timestr, ipath->signature, action);
  free(timestr);

  cyc_printf(ev->fd, outstr);
}

void event_log_group(struct event *ev, struct group* group)
{

  if(!ev->fd) return;

  int num_ipaths_not_probed = dlist_size(group->ipaths);
  int num_ipaths_verified = dlist_size(group->ipaths_verified);
  int num_probes_sent = group->probes_sent;
  int num_changes_verified = group->changes_verified;
  int num_unsucc_probes_since_succ = group->unsucc_probes_since_succ;
  int intersection_size = group->intersection_size;
  int num_newpaths = group->num_newpaths;
  uint32_t signature = group->signature;
  double change_prob = group->change_prob;
  int set_verified = group->set_verified;

   char outstr[MAX_CHAR_LOG_LINE];

  char *timestr = event_ident_str();
  snprintf(outstr, MAX_CHAR_LOG_LINE, "group eventid=%" PRIu64 " log_time=%s intersection_size=%d "
      "ipaths_not_probed=%d ipaths_verified=%d new_paths=%d num_changes_verified=%d "
      "num_unsucc_probes_since_succ=%d change_prob=%.2f sign=%u set_verified=%d "
      "probes_sent=%d log_type=verified\n", ev->id, timestr,
      intersection_size, num_ipaths_not_probed, num_ipaths_verified, num_newpaths,
      num_changes_verified, num_unsucc_probes_since_succ, change_prob, signature, 
      set_verified, num_probes_sent);
  free(timestr);

  cyc_printf(ev->fd, outstr);
}

void event_log_pending_remap(struct event *ev)
{

  if(!ev->fd) return;
  
	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &ev->dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';

  char outstr[MAX_CHAR_LOG_LINE], tempstr[MAX_CHAR_LOG_LINE];
  outstr[0] = '\0'; 

  char *timestr = event_ident_str();
  sprintf(outstr, "event eventid=%" PRIu64 " dst=%s log_time=%s "
      "num_groups=%d num_groups_processed=%d pending_probes=%d "
      "pending_remaps=%d log_type=pending_remapping\n", ev->id, addr, timestr, 
      dlist_size(ev->groups), dlist_size(ev->groups_verified), ev->pending_probes, 
      map_count(ev->pending_remaps));
  free(timestr);

  cyc_printf(ev->fd, outstr);
}

void event_log_remap(struct event *ev, uint32_t dst_ipath)
{

  if(!ev->fd) return;
  
	char addr_ev[INET_ADDRSTRLEN];
  char addr_ipath[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &ev->dst, addr_ev, INET_ADDRSTRLEN)) 
    addr_ev[0] = '\0';
  if(!inet_ntop(AF_INET, &dst_ipath, addr_ipath, INET_ADDRSTRLEN)) 
    addr_ipath[0] = '\0';

  char outstr[MAX_CHAR_LOG_LINE];
  outstr[0] = '\0'; 

  char *timestr = event_ident_str();
  sprintf(outstr, "event eventid=%" PRIu64 " dst=%s log_time=%s "
      "ipath_remapped=%s pending_remaps=%d log_type=remap\n", ev->id, 
      addr_ev, timestr, addr_ipath, map_count(ev->pending_remaps));
  free(timestr);

  cyc_printf(ev->fd, outstr);
}

void event_log_init(struct event *ev)
{

  if(!ev->fd) return;

	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &ev->dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';

  char outstr[MAX_CHAR_LOG_LINE], tempstr[MAX_CHAR_LOG_LINE];
  outstr[0] = '\0';
  
  char *timestr = event_ident_str();
  sprintf(outstr, "event eventid=%" PRIu64 " lcz_size=%d dst=%s log_time=%s "
      "path_enq_time=%s num_groups=%d num_ipaths=%d", 
      ev->id, ev->lcz_size, addr, timestr, ev->path_enq_time, 
      dlist_size(ev->groups), map_count(ev->dst2ipath)); 
  free(timestr);
  
  for(int i=0; i < ev->lcz_size; i++){
    struct hop_lcz *hl = &ev->hops_lcz[i];
    snprintf(tempstr, MAX_CHAR_LOG_LINE, "%s ttl=%d|hop=%s|probes=%d", outstr, 
        pathhop_ttl(hl->hop), pathhop_tostr_short(hl->hop), hl->probes_sent); 
    snprintf(outstr, MAX_CHAR_LOG_LINE, "%s", tempstr);
  }
  snprintf(tempstr, MAX_CHAR_LOG_LINE, "%s log_type=init\n", outstr);
  snprintf(outstr, MAX_CHAR_LOG_LINE, "%s", tempstr);
  cyc_printf(ev->fd, outstr);
}

void event_log_repeated(struct event *ev)
{

  if(!ev->fd) return;

	char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &ev->dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';

  char outstr[MAX_CHAR_LOG_LINE], tempstr[MAX_CHAR_LOG_LINE];
  outstr[0] = '\0';
  
  char *timestr = event_ident_str();
  sprintf(outstr, "event eventid=%" PRIu64 " lcz_size=%d dst=%s log_time=%s "
      "path_enq_time=%s num_groups=%d num_ipaths=%d", 
      ev->id, ev->lcz_size, addr, timestr, ev->path_enq_time, 
      dlist_size(ev->groups), map_count(ev->dst2ipath)); 
  free(timestr);
  
  for(int i=0; i < ev->lcz_size; i++){
    struct hop_lcz *hl = &ev->hops_lcz[i];
    snprintf(tempstr, MAX_CHAR_LOG_LINE, "%s ttl=%d|hop=%s|probes=%d", outstr, 
        pathhop_ttl(hl->hop), pathhop_tostr_short(hl->hop), hl->probes_sent); 
    snprintf(outstr, MAX_CHAR_LOG_LINE, "%s", tempstr);
  }
  snprintf(tempstr, MAX_CHAR_LOG_LINE, "%s log_type=repeated\n", outstr);
  snprintf(outstr, MAX_CHAR_LOG_LINE, "%s", tempstr);
  cyc_printf(ev->fd, outstr);
}

void event_log_end(struct event *ev)
{

  if(!ev->fd) return;
	
  char addr[INET_ADDRSTRLEN];
	if(!inet_ntop(AF_INET, &ev->dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';

  char outstr[MAX_CHAR_LOG_LINE], tempstr[MAX_CHAR_LOG_LINE];
  outstr[0] = '\0'; 

  char *timestr = event_ident_str();
  sprintf(outstr, "event eventid=%" PRIu64 " dst=%s log_time=%s "
      "num_groups_processed=%d pending_probes=%d pending_remaps=%d "
      "num_ipaths=%d", 
      ev->id, addr, timestr, dlist_size(ev->groups_verified), 
      ev->pending_probes, map_count(ev->pending_remaps), map_count(ev->dst2ipath));
  free(timestr);

  for(int i=0; i < ev->lcz_size; i++){
    struct hop_lcz *hl = &ev->hops_lcz[i];
    snprintf(tempstr, MAX_CHAR_LOG_LINE, "%s ttl=%d|hop=%s|probes=%d", outstr, 
        pathhop_ttl(hl->hop), pathhop_tostr_short(hl->hop), hl->probes_sent); 
    snprintf(outstr, MAX_CHAR_LOG_LINE, "%s", tempstr);
  }

  snprintf(tempstr, MAX_CHAR_LOG_LINE, "%s log_type=end\n", outstr);
  snprintf(outstr, MAX_CHAR_LOG_LINE, "%s", tempstr);

  cyc_printf(ev->fd, outstr);

}

void event_log_asn_info(uint32_t dst, int branch_asn,
  float percentage, int branch_ttl, struct cyclic *fd)
{
  
  char addr[INET_ADDRSTRLEN];
  if(!inet_ntop(AF_INET, &dst, addr, INET_ADDRSTRLEN)) addr[0] = '\0';

  char *timestr = event_ident_str();
  cyc_printf(fd, "event dst=%s log_time=%s branch_asn=%d "
      "percentage_paths=%.2f branch_ttl=%d log_type=asn_info\n", 
      addr, timestr, branch_asn, percentage, branch_ttl); 
  free(timestr);

}

void event_destroy(void *data)
{
  struct event *event = (struct event*)data;
  //event_log(event);
  map_destroy(event->dst2group, NULL);
  map_destroy(event->verified_dst2group, NULL);
  map_destroy(event->dst2ipath, NULL);
  map_destroy(event->pending_remaps, NULL);
  dlist_destroy(event->groups, group_destroy);
  dlist_destroy(event->groups_verified, group_destroy);
  free(event->path_enq_time);
  for(int i=0; i < event->lcz_size; i++) 
    pathhop_destroy(event->hops_lcz[i].hop);
  free(event);
}

/* ---------------- misc functions ----------------- */
static char * event_ident_str(void)/*{{{*/
{
	struct tm gmtm;
	time_t timett = time(NULL);
	gmtime_r(&timett, &gmtm);
	char *ident = malloc(256);
	if(!ident) logea(__FILE__, __LINE__, NULL);
	strftime(ident, 256, "%Y%m%d%H%M%S", &gmtm);
	return ident;
}/*}}}*/