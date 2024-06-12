#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "../src/prober.h"
#include "../src/path.h"
#include "../src/log.h"
#include "../src/pavl.h"
#include "../src/events.h"

void test0(void);
void test1(void);
void test2(void);
void test3(void);
void test4(void);
void test5(void);

int main(int argc, char **argv)
{
    log_init(LOG_EXTRA, "test-path.log", 1, 1024*1024*16);
    srand48(time(NULL));

    test0();
    test1();
    test2();
    test3();
    test4();
    test5();

    log_destroy();
    exit(EXIT_SUCCESS);
}

void test0() /* {{{ */
{
  printf("##### test-event 0 #####\n");
  uint32_t dst;
  struct ipath *ipath;
  struct group *group;

  group = group_create(5, 5, 7); // Random parameters -- does not matter for this test!

  inet_pton(AF_INET, "1.1.1.1", &dst); 
  ipath = ipath_create(dst);
  ipath_add_hop_to_ipath(ipath, 2, 2, 3, 0);
  ipath_add_hop_to_ipath(ipath, 3, 1, 4, 0);
  ipath_add_hop_to_ipath(ipath, 4, 3, 5, 0);
  group_add_ipath(group, ipath);

  inet_pton(AF_INET, "1.1.1.2", &dst); 
  ipath = ipath_create(dst);
  ipath_add_hop_to_ipath(ipath, 3, 4, 3, 0);
  ipath_add_hop_to_ipath(ipath, 4, 5, 4, 0);
  group_add_ipath(group, ipath);

  if(group_size(group) != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  ipath = group_pop_ipath(group);
  if(ipath_get_intersection_size(ipath) != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  struct hop_ipath* hi = ipath_get_ipath_hop_by_lcz_hop(ipath, 4);
  if(hi->idx != 3 && hi->flowid != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  hi = ipath_get_ipath_hop_by_lcz_hop(ipath, 5);
  if(hi->idx != 4 && hi->flowid != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  ipath_destroy((void*) ipath);

  ipath = group_pop_ipath(group);
  if(ipath_get_intersection_size(ipath) != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  hi = ipath_get_ipath_hop_by_lcz_hop(ipath, 3);
  if(hi->idx != 3 && hi->flowid != 4) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  hi = ipath_get_ipath_hop_by_lcz_hop(ipath, 4);
  if(hi->idx != 4 && hi->flowid != 5) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  ipath_destroy((void*) ipath);   

  if(group_size(group) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  group_destroy((void*) group);
}

void test1() /* {{{ */
{
  // SBRC Paper test

  printf("##### test-event 1 #####\n");
	char *pstr1 = "1.1.1.0 20.20.20.1 1 1.1.1.1:0:0.00,0.00,0.00,0.00:|"
      "2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:"
      "|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:"
      "|8.8.8.8:0:0.00,0.00,0.00,0.00:|9.9.9.9:0:0.00,0.00,0.00,0.00:"
      "|20.20.20.1:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.0 20.20.20.1 1 1.1.1.1:0:0.00,0.00,0.00,0.00:|"
      "2.2.2.2:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:"
      "|7.7.7.7:0:0.00,0.00,0.00,0.00:|8.8.8.8:0:0.00,0.00,0.00,0.00:"
      "|9.9.9.9:0:0.00,0.00,0.00,0.00:|20.20.20.1:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);

	uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
		PATH_DIFF_FLAG_FILL_MISSING ;

  struct path_lczs *pl = path_diff(p1, p2, flags);
	int *lcz_hops_old = path_lczs_hops_old(pl, 0);
	int lcz_len_old = path_lczs_len_old(pl, 0);

  if(lcz_len_old != 5) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  uint32_t dst;
  inet_pton(AF_INET, "20.20.20.1", &dst);
	struct event *ev =  event_create(p1, dst, lcz_hops_old, 
      lcz_len_old, 1, "20221010010101", NULL);

  struct ipath *ipath;
  inet_pton(AF_INET, "20.20.20.2", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  
  inet_pton(AF_INET, "20.20.20.3", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  
  inet_pton(AF_INET, "20.20.20.4", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.5", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.6", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.7", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.8", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  ev_add_ipath_info(ev, dst,  4, 1, 4, 0);
  
  inet_pton(AF_INET, "20.20.20.9", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  ev_add_ipath_info(ev, dst,  4, 1, 4, 0);

  event_create_groups(ev);
  
  uint32_t dst_pop, dst_pop1, dst_pop2;
  uint8_t ttl, flowid;

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.8", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_CHANGE);
  event_add_remap(ev, dst_pop);
  dst_pop1 = dst_pop;

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.9", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_CHANGE);
  if(event_num_groups(ev) != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_add_remap(ev, dst_pop);
  dst_pop2 = dst_pop;

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.4", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_NOCHANGE);

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.2", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_NOCHANGE);

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.3", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_NOCHANGE);
  if(event_num_groups(ev) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.5", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_NOCHANGE);

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.6", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event_is_verified(ev)) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_NOCHANGE);
  //if(!event_is_verified(ev)) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  if(!event_is_pending_remap(ev)) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_delete_remap(ev, dst_pop1);
  if(!event_is_pending_remap(ev)) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_delete_remap(ev, dst_pop2);
  if(event_is_pending_remap(ev)) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  path_lczs_destroy(pl);
  event_destroy((void*) ev);
  path_destroy(p1);
	path_destroy(p2);
}

void test2() /* {{{ */
{
  printf("##### test-event 2 #####\n");
	char *pstr1 = "1.1.1.0 20.20.20.1 1 1.1.1.1:0:0.00,0.00,0.00,0.00:|"
      "2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:"
      "|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:"
      "|8.8.8.8:0:0.00,0.00,0.00,0.00:|9.9.9.9:0:0.00,0.00,0.00,0.00:"
      "|20.20.20.1:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.0 20.20.20.1 1 1.1.1.1:0:0.00,0.00,0.00,0.00:|"
      "2.2.2.2:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:"
      "|7.7.7.7:0:0.00,0.00,0.00,0.00:|8.8.8.8:0:0.00,0.00,0.00,0.00:"
      "|9.9.9.9:0:0.00,0.00,0.00,0.00:|20.20.20.1:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);

	uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
		PATH_DIFF_FLAG_FILL_MISSING ;

  struct path_lczs *pl = path_diff(p1, p2, flags);
	int *lcz_hops_old = path_lczs_hops_old(pl, 0);
	int lcz_len_old = path_lczs_len_old(pl, 0);

  if(lcz_len_old != 5) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  uint32_t dst;
  inet_pton(AF_INET, "20.20.20.1", &dst);
	struct event *ev =  event_create(p1, dst, lcz_hops_old, 
      lcz_len_old, 1, "20221010010101", NULL);

  struct ipath *ipath;
  inet_pton(AF_INET, "20.20.20.2", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  
  inet_pton(AF_INET, "20.20.20.3", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  
  inet_pton(AF_INET, "20.20.20.4", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.5", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.6", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.7", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.8", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  ev_add_ipath_info(ev, dst,  4, 1, 4, 0);
  
  inet_pton(AF_INET, "20.20.20.9", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  ev_add_ipath_info(ev, dst,  4, 1, 4, 0);
  
  event_create_groups(ev);

  uint32_t dst_pop;
  uint8_t ttl, flowid;

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.8", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.4", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.2", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  if(dst_pop != UINT32_MAX) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  inet_pton(AF_INET, "20.20.20.4", &dst); 
  event_update(ev, dst, PROBE_FOUND_NOCHANGE);

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  inet_pton(AF_INET, "20.20.20.5", &dst); 
  if(dst_pop != dst) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  path_lczs_destroy(pl);
  event_destroy((void*) ev);
  path_destroy(p1);
	path_destroy(p2);
}

void test3() /* {{{ */
{
  printf("##### test-event 3 #####\n");
	char *pstr1 = "1.1.1.0 21.21.21.1 1 1.1.1.1:0:0.00,0.00,0.00,0.00:|"
      "2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:"
      "|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:"
      "|8.8.8.8:0:0.00,0.00,0.00,0.00:|9.9.9.9:0:0.00,0.00,0.00,0.00:"
      "|20.20.20.1:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.0 21.21.21.1 1 1.1.1.1:0:0.00,0.00,0.00,0.00:|"
      "2.2.2.2:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:"
      "|7.7.7.7:0:0.00,0.00,0.00,0.00:|8.8.8.8:0:0.00,0.00,0.00,0.00:"
      "|9.9.9.9:0:0.00,0.00,0.00,0.00:|20.20.20.1:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);

	uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
		PATH_DIFF_FLAG_FILL_MISSING ;

  struct path_lczs *pl = path_diff(p1, p2, flags);
	int *lcz_hops_old = path_lczs_hops_old(pl, 0);
	int lcz_len_old = path_lczs_len_old(pl, 0);

  if(lcz_len_old != 5) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  uint32_t dst;
  inet_pton(AF_INET, "21.21.21.1", &dst);
	struct event *ev =  event_create(p1, dst, lcz_hops_old, 
      lcz_len_old, 1, "20221010010101", NULL);

  struct ipath *ipath;
  char dst_str[INET_ADDRSTRLEN];
  for(int i=0; i < 50; i++){
    snprintf(dst_str, INET_ADDRSTRLEN, "20.20.20.%d", i+1);
    inet_pton(AF_INET, dst_str, &dst);
    
    ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
    
  }

  event_create_groups(ev);

  if(event_num_groups(ev) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  
  uint32_t dst_pop;
  uint8_t ttl, flowid;
  for(int i=0; i < 30; i++){
    event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
    if(dst_pop == UINT32_MAX) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
    event_update(ev, dst_pop, PROBE_FOUND_CHANGE);
  }

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  if(dst_pop != UINT32_MAX) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(!event_is_verified(ev)) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  path_lczs_destroy(pl);
  event_destroy((void*) ev);
  path_destroy(p1);
	path_destroy(p2);
}

void test4() /* {{{ */
{
  printf("##### test-event 4 #####\n");
	char *pstr1 = "1.1.1.0 21.21.21.1 1 1.1.1.1:0:0.00,0.00,0.00,0.00:|"
      "2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:"
      "|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:"
      "|8.8.8.8:0:0.00,0.00,0.00,0.00:|9.9.9.9:0:0.00,0.00,0.00,0.00:"
      "|20.20.20.1:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.0 21.21.21.1 1 1.1.1.1:0:0.00,0.00,0.00,0.00:|"
      "2.2.2.2:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:"
      "|7.7.7.7:0:0.00,0.00,0.00,0.00:|8.8.8.8:0:0.00,0.00,0.00,0.00:"
      "|9.9.9.9:0:0.00,0.00,0.00,0.00:|20.20.20.1:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);

	uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
		PATH_DIFF_FLAG_FILL_MISSING ;

  struct path_lczs *pl = path_diff(p1, p2, flags);
	int *lcz_hops_old = path_lczs_hops_old(pl, 0);
	int lcz_len_old = path_lczs_len_old(pl, 0);

  if(lcz_len_old != 5) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  uint32_t dst;
  inet_pton(AF_INET, "21.21.21.1", &dst);
	struct event *ev =  event_create(p1, dst, lcz_hops_old, 
      lcz_len_old, 1, "20221010010101", NULL);

  struct ipath *ipath;
  char dst_str[INET_ADDRSTRLEN];
  for(int i=0; i < 50; i++){
    snprintf(dst_str, INET_ADDRSTRLEN, "20.20.20.%d", i+1);
    inet_pton(AF_INET, dst_str, &dst);
    
    ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
    
  }

  for(int i=0; i < 50; i++){
    snprintf(dst_str, INET_ADDRSTRLEN, "20.20.21.%d", i+1);
    inet_pton(AF_INET, dst_str, &dst);
    
    ev_add_ipath_info(ev, dst,  4, 2, 4, 0);
    
  }

  event_create_groups(ev);

  if(event_num_groups(ev) != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  
  uint32_t dst_pop;
  uint8_t ttl, flowid;
  for(int i=0; i < 30; i++){
    event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
    if(dst_pop == UINT32_MAX) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
    event_update(ev, dst_pop, PROBE_FOUND_CHANGE);
  }

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  if(dst_pop != UINT32_MAX) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event_is_verified(ev)) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  for(int i=0; i < 30; i++){
    event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
    if(dst_pop == UINT32_MAX) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
    event_update(ev, dst_pop, PROBE_FOUND_CHANGE);
  }

  event_pop_ipath_info(ev, &dst_pop, &ttl, &flowid);
  if(dst_pop != UINT32_MAX) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(!event_is_verified(ev)) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  path_lczs_destroy(pl);
  event_destroy((void*) ev);
  path_destroy(p1);
	path_destroy(p2);
}

void test5() /* {{{ */
{
  printf("##### test-event 5 #####\n");
	char *pstr1 = "1.1.1.0 20.20.20.1 1 1.1.1.1:0:0.00,0.00,0.00,0.00:|"
      "2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:"
      "|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:"
      "|8.8.8.8:0:0.00,0.00,0.00,0.00:|9.9.9.9:0:0.00,0.00,0.00,0.00:"
      "|20.20.20.1:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.0 20.20.20.1 1 1.1.1.1:0:0.00,0.00,0.00,0.00:|"
      "2.2.2.2:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:"
      "|7.7.7.7:0:0.00,0.00,0.00,0.00:|8.8.8.8:0:0.00,0.00,0.00,0.00:"
      "|9.9.9.9:0:0.00,0.00,0.00,0.00:|20.20.20.1:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);

	uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
		PATH_DIFF_FLAG_FILL_MISSING ;

  struct path_lczs *pl = path_diff(p1, p2, flags);
	int *lcz_hops_old = path_lczs_hops_old(pl, 0);
	int lcz_len_old = path_lczs_len_old(pl, 0);

  if(lcz_len_old != 5) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  uint32_t dst;
  inet_pton(AF_INET, "20.20.20.1", &dst);
	struct event *ev =  event_create(p1, dst, lcz_hops_old, 
      lcz_len_old, 1, "20221010010101", NULL);

  struct ipath *ipath;
  inet_pton(AF_INET, "20.20.20.2", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  
  inet_pton(AF_INET, "20.20.20.3", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  
  inet_pton(AF_INET, "20.20.20.4", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.5", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.6", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.7", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  
  inet_pton(AF_INET, "20.20.20.8", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  ev_add_ipath_info(ev, dst,  4, 1, 4, 0);
  
  inet_pton(AF_INET, "20.20.20.9", &dst); 
  ev_add_ipath_info(ev, dst,  1, 1, 1, 0);
  ev_add_ipath_info(ev, dst,  2, 1, 2, 0);
  ev_add_ipath_info(ev, dst,  3, 1, 3, 0);
  ev_add_ipath_info(ev, dst,  4, 1, 4, 0);

  event_create_groups(ev);

  uint32_t dst_pop, dst_pop1, dst_pop2;
  uint8_t verified;

  inet_pton(AF_INET, "20.20.20.99", &dst_pop); 
  verified = event_set_ipath_verified(ev, dst_pop);
  if(verified) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  inet_pton(AF_INET, "20.20.20.8", &dst_pop); 
  verified = event_set_ipath_verified(ev, dst_pop);
  if(!verified) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_CHANGE);

  inet_pton(AF_INET, "20.20.20.9", &dst_pop); 
  verified = event_set_ipath_verified(ev, dst_pop);
  if(!verified) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_CHANGE);
  if(event_num_groups(ev) != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  inet_pton(AF_INET, "20.20.20.4", &dst_pop); 
  verified = event_set_ipath_verified(ev, dst_pop);
  if(!verified) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_NOCHANGE);

  inet_pton(AF_INET, "20.20.20.2", &dst_pop); 
  verified = event_set_ipath_verified(ev, dst_pop);
  if(!verified) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_NOCHANGE);

  inet_pton(AF_INET, "20.20.20.3", &dst_pop); 
  verified = event_set_ipath_verified(ev, dst_pop);
  if(!verified) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_NOCHANGE);
  if(event_num_groups(ev) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  inet_pton(AF_INET, "20.20.20.5", &dst_pop); 
  verified = event_set_ipath_verified(ev, dst_pop);
  if(!verified) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_CHANGE);

  inet_pton(AF_INET, "20.20.20.6", &dst_pop); 
  verified = event_set_ipath_verified(ev, dst_pop);
  if(!verified) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event_is_verified(ev)) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  event_update(ev, dst_pop, PROBE_FOUND_NOCHANGE);
  //if(!event_is_verified(ev)) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  path_lczs_destroy(pl);
  event_destroy((void*) ev);
  path_destroy(p1);
	path_destroy(p2);
}
  
  