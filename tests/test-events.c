#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "../src/path.h"
#include "../src/log.h"
#include "../src/pavl.h"
#include "../src/events.h"

void test0(void);
void test1(void);
void test2(void);
void test3(void);
void test4(void);

int main(int argc, char **argv)
{
    log_init(LOG_EXTRA, "test-path.log", 1, 1024*1024*16);
    srand48(time(NULL));

    test0();
    test1();
    test2();

    log_destroy();
    exit(EXIT_SUCCESS);
}

void test0() /* {{{ */
{
  printf("##### test-event 0 #####\n");
  uint32_t dst;
  struct ipath *ipath;
  struct group *group;

  group = group_create(5, 7);

  inet_pton(AF_INET, "1.1.1.1", &dst); 
  ipath = ipath_create(dst, 4, 3, 0);
  group_add_ipath(group, ipath);

  inet_pton(AF_INET, "1.1.1.2", &dst); 
  ipath = ipath_create(dst, 5, 2, 0);
  group_add_ipath(group, ipath);

  if(group_size(group) != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  ipath = group_pop_ipath(group);
  if(ipath_get_ttl_candidate(ipath) != 4) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(ipath_get_intersection_size(ipath) != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  ipath_destroy((void*) ipath);

  if(group_size(group) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  group_destroy((void*) group);
}

void test1() /* {{{ */
{
  printf("##### test-event 1 #####\n");
  uint32_t dst;
  struct ipath *ipath;

  inet_pton(AF_INET, "1.1.1.1", &dst);
  struct event *ev = event_create(dst, 4, 1);

  inet_pton(AF_INET, "1.1.1.2", &dst);
  event_add_ipath(ev, dst, 5, 3, 0);
  inet_pton(AF_INET, "1.1.1.3", &dst);
  event_add_ipath(ev, dst, 5, 3, 0);
  inet_pton(AF_INET, "1.1.1.4", &dst);
  event_add_ipath(ev, dst, 5, 3, 0);
  inet_pton(AF_INET, "1.1.1.5", &dst);
  event_add_ipath(ev, dst, 5, 3, 0);
  inet_pton(AF_INET, "1.1.1.6", &dst);
  event_add_ipath(ev, dst, 5, 3, 0);
  inet_pton(AF_INET, "1.1.1.7", &dst);
  event_add_ipath(ev, dst, 5, 2, 0);
  inet_pton(AF_INET, "1.1.1.8", &dst);
  event_add_ipath(ev, dst, 5, 2, 0);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 3)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 3)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 3)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 3)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 2)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 2)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  if(event_num_groups(ev) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_destroy(ev);

}


void test2() /* {{{ */
{
  printf("##### test-event 2 #####\n");
  uint32_t dst;
  struct ipath *ipath;

  inet_pton(AF_INET, "1.1.1.1", &dst);
  struct event *ev = event_create(dst, 4, 1);

  inet_pton(AF_INET, "1.1.1.2", &dst);
  event_add_ipath(ev, dst, 5, 3, 0);
  inet_pton(AF_INET, "1.1.1.3", &dst);
  event_add_ipath(ev, dst, 5, 3, 0);
  inet_pton(AF_INET, "1.1.1.4", &dst);
  event_add_ipath(ev, dst, 5, 3, 0);
  inet_pton(AF_INET, "1.1.1.5", &dst);
  event_add_ipath(ev, dst, 5, 3, 0);
  inet_pton(AF_INET, "1.1.1.6", &dst);
  event_add_ipath(ev, dst, 5, 3, 0);
  inet_pton(AF_INET, "1.1.1.7", &dst);
  event_add_ipath(ev, dst, 5, 2, 0);
  inet_pton(AF_INET, "1.1.1.8", &dst);
  event_add_ipath(ev, dst, 5, 2, 0);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 3)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 3)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 3)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 3)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_CHANGE);
  ipath_destroy(ipath);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 3)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  ipath = event_pop_ipath(ev);
  if(ipath_get_intersection_size(ipath) != 2)  printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, ipath_get_dst(ipath), PROBE_FOUND_NOCHANGE);
  ipath_destroy(ipath);

  if(event_num_groups(ev) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_destroy(ev);

}