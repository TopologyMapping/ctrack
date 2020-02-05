#include "events.h"

/* ----------------  Intersecting path functions ----------------- */
struct intersecting_path* intersecting_path_create(uint32_t dst){ /* {{{ */

  struct intersecting_path *path = malloc(sizeof(struct intersecting_path));

  path->dst = dst;

  path->intersection_size = 0;
  path->intersection_lcz = malloc(10*sizeof(uint8_t));
  path->intersection_path = malloc(10*sizeof(uint8_t));

  return path;
} /* }}} */

void intersecting_path_update(struct intersecting_path *path, /* {{{ */
    uint8_t ttl_lcz, uint8_t ttl_path){

  path->intersection_lcz[path->intersection_size] = ttl_lcz;
  path->intersection_path[path->intersection_size] = ttl_path;

  path->intersection_size++;
  if(path->intersection_size % 10 != 0) return;

  // Extend vectors
  int factor = path->intersection_size + 10;
  path->intersection_lcz = (uint8_t*) realloc(path->intersection_lcz, factor * sizeof(uint8_t));
  path->intersection_lcz = (uint8_t*) realloc(path->intersection_path, factor * sizeof(uint8_t));

} /* }}} */

void intersecting_path_destroy(void *data){ /* {{{ */

  struct intersecting_path *path = (struct intersecting_path *)data;

  free(path->intersection_lcz);
  free(path->intersection_path);
  free(path);

} /* }}} */

int intersecting_path_cmp(const void *v1, const void *v2, void *dummy){ /* {{{ */
  struct intersecting_path* ipath1 = (struct intersecting_path*) v1;
  struct intersecting_path* ipath2 = (struct intersecting_path*) v2;

  return(map_cmp_uint32(&(ipath1->dst), &(ipath2->dst), NULL));
} /* }}} */

char* intersecting_path_str(void *data){ /* {{{ */

  struct intersecting_path* ipath = (struct intersecting_path*) data;

  char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
  inet_ntop(AF_INET, &(ipath->dst), dst_str, INET_ADDRSTRLEN);
  char *str = malloc(500 * sizeof(char));

  sprintf(str, "dst: %s\n", dst_str);
  sprintf(str + strlen(str), "intersection size: %d\n", ipath->intersection_size);

  sprintf(str + strlen(str), "intersection_lcz: ");
  for(int i=0; i < ipath->intersection_size; i++)
    sprintf(str + strlen(str), "%d,", ipath->intersection_lcz[i]);

  sprintf(str + strlen(str), "\nintersection_path: ");
  for(int i=0; i < ipath->intersection_size; i++)
      sprintf(str + strlen(str),"%d,", ipath->intersection_path[i]);
  sprintf(str + strlen(str), "\n");

  return str;
} /* }}} */

/* ----------------  Intersecting group functions ----------------- */
struct group* group_create(uint8_t *intersection, uint8_t intersection_size){ /* {{{ */

  struct group *group = malloc(sizeof(struct group));

  group->ipaths = malloc(10*sizeof(struct intersecting_path*));
  group->size = 0;
  group->remap_pos = 0;

  group->intersection = malloc(intersection_size*sizeof(uint8_t));
  for(int i=0; i < intersection_size; i++)
    group->intersection[i] = intersection[i];
  group->intersection_size = intersection_size;

  return group;

} /* }}} */

void group_add_ipath(struct group* group, struct intersecting_path* ipath){ /* {{{ */

  group->ipaths[group->size] = ipath;
  group->size++;

  // Extend vectors
  if(group->size % 10 != 0) return;

  int factor = group->size + 10;
  group->ipaths = realloc(group->ipaths, factor * sizeof(struct intersecting_path*));


} /* }}} */

int group_compare(const void *v1, const void *v2) { /* {{{ */
  struct group *g1 = (struct group *)v1;
  struct group *g2 = (struct group *)v2;

  // Reverse sort
  if(g1->intersection_size > g2->intersection_size) return -1;
  if(g1->intersection_size < g2->intersection_size) return 1;
  return 0;

} /* }}} */

void group_destroy(void* data){ /* {{{ */

  struct group* group = (struct group*) data;

  for(int i=0; i < group->size; i++)
    intersecting_path_destroy(group->ipaths[i]);
  free(group->ipaths);
  free(group->intersection);
  free(group);

} /* }}} */

char* group_str(void *data){ /* {{{ */

  struct group* group = (struct group*) data;

  char *str = malloc(10000*sizeof(char));

  printf("intersection_size: %" PRIu8 "\n", group->intersection_size);
  sprintf(str, "group_size: %d\n", group->size);
  sprintf(str + strlen(str), "remap_pos: %d\n", group->remap_pos);
  sprintf(str + strlen(str), "intersection_size: %" PRIu8 "\n", group->intersection_size);
  sprintf(str + strlen(str), "intersection: ");

  for(int i=0; i < group->intersection_size; i++)
    sprintf(str + strlen(str),"%" PRIu8 ",", group->intersection[i]);

  sprintf(str + strlen(str), "\n");

  return str;

} /* }}} */

/* ----------------  Event functions ----------------- */
struct event* event_create(struct path_changes *pc, uint32_t dst){ /* {{{ */

  struct event* event = malloc(sizeof(struct event));
  event->groups = (struct group**)malloc(10*sizeof(struct group*));

  event->num_groups = 0;
  event->lcz_size = path_pc_num_changes_old(pc);

  event->ipaths = map_create(intersecting_path_cmp, NULL, NULL);

  event->lcz = malloc(event->lcz_size * sizeof(int));
  int *hops_change = path_pc_changes_old(pc);

  int skip_branch = 1;
  int j = 0;
  for(int i=0; i < event->lcz_size; i++){
    if(hops_change[i] == -4){skip_branch = 1; continue;}
    if(skip_branch){skip_branch = 0; continue;}
    event->lcz[j] = hops_change[i];
    j++;
  }

  event->lcz_size = j;
  event->dst = dst;

  return event;

} /* }}} */

int event_get_ipath_group(struct event* event, struct intersecting_path* ipath){ /* {{{ */

  for(int i=0; i < event->num_groups; i++){
      struct group* g = event->groups[i];
      if(g->intersection_size != ipath->intersection_size) continue;

      int equal = 1;
      for(int j=0; j < g->intersection_size; j++){
        if(g->intersection[j] != ipath->intersection_lcz[j]){
          equal = 0;
          break;
        }
      }

      if(equal) return i;
  }

  return -1;

} /* }}} */

struct intersecting_path* event_get_ipath(struct event* event, struct path* p_targ, /* {{{ */
          struct path* p_cand){

  struct intersecting_path* ipath = intersecting_path_create(path_dst(p_cand));

  // Parse the LCZ (i = 1 ignores branch)
  for(int i = 0; i < event->lcz_size; i++) {

    int ttl_lcz_i = event->lcz[i];

    // Check if path split at source.
    if(ttl_lcz_i == -1) continue;

    // Check if path joined at end.
    struct pathhop *hop = path_get_pathhop(p_targ, ttl_lcz_i);
    if(!hop) continue;

    /* Do not overlap stars */
    if(pathhop_star(hop)) continue;

    /* Verify overlap */
    uint8_t ttl_path_i = path_detect_overlap(p_cand, hop);

    /* If UINT8_MAX is found, no overlap occured*/
    if(ttl_path_i == UINT8_MAX) continue;

    intersecting_path_update(ipath, ttl_lcz_i, ttl_path_i);
  }

  return ipath;

} /* }}} */

void event_add_ipath(struct event* event, struct intersecting_path* ipath){ /* {{{ */

  if(map_find(event->ipaths, ipath, NULL) || ipath->intersection_size == 0){
    intersecting_path_destroy(ipath);
    return;
  }
  map_assert_insert(event->ipaths, &(ipath->dst), ipath);

  int ipath_group = event_get_ipath_group(event, ipath);
  if(ipath_group == -1){
    struct group* group = group_create(ipath->intersection_lcz, ipath->intersection_size);
    event->groups[event->num_groups] = group;
    ipath_group = event->num_groups;
    event->num_groups++;
  }
  group_add_ipath(event->groups[ipath_group], ipath);
  assert(ipath->intersection_size == event->groups[ipath_group]->intersection_size);

  // Extend vectors
  if(event->num_groups % 10 != 0) return;

  int factor = event->num_groups + 10;
  event->groups = (struct group**)realloc(event->groups, factor * sizeof(struct group*));

} /* }}} */

void event_destroy(void* data){ /* {{{ */

  struct event* event = (struct event*) data;

  for(int i=0; i < event->num_groups; i++)
      group_destroy(event->groups[i]);

  map_destroy(event->ipaths, NULL);
  free(event->lcz);
  free(event->groups);
  free(event);

} /* }}} */

void event_print(struct event* event){ /* {{{ */

  char dst_str[INET_ADDRSTRLEN] = "0.0.0.0";
  inet_ntop(AF_INET, &(event->dst), dst_str, INET_ADDRSTRLEN);

  printf("dst: %s\n", dst_str);
  printf("lcz size: %d\n", event->lcz_size);
  printf("lcz: ");

  for(int i=0; i < event->lcz_size; i++) printf("%d,", event->lcz[i]);
  printf("\n");

  printf("num_groups: %d\n", event->num_groups);
  for(int i=0; i < event->num_groups; i++){
    char *g = group_str(event->groups[i]);
    printf("%s\n",g);
    free(g);
  }

} /* }}} */

/* MOVE THIS FUNCTION TO DTRACK */
struct event* event_process(struct path *oldpath, struct path *newpath, /* {{{ */
        uint32_t dst, void *vt){

  struct dtrack *dt = (struct dtrack *)vt;

  uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
      PATH_DIFF_FLAG_FILL_MISSING;

  struct path_changes *pc = path_diff(oldpath, newpath, flags);
  struct event* event = event_create(pc, dst);

  // For each dst in topology
  for(int j = 0; j < dt->dstcnt; j++) {

    // Check if path exists
    if(dt->dstlist[j] == dst) continue;

    struct path *p = map_find(dt->dst2path, &dt->dstlist[j], NULL);
    struct intersecting_path* ipath = event_get_ipath(event, oldpath, p);

    if(ipath->intersection_size > 0) event_add_ipath(event, ipath);
  }
  path_pc_destroy(pc);

  return event;

} /* }}} */




