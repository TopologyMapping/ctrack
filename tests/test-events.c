//#include "src/events.h"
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
    test3();
    test4();

    log_destroy();
    exit(EXIT_SUCCESS);
}

void test0() /* {{{ */
{
  printf("##### test-path 0 #####\n");

  char *p1str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
  char *p2str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
  char *p3str = "1.1.1.1 11.11.11.12 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:;13.13.13.13:1:0.00,0.00,0.00,0.00:;14.14.14.14:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.12:0:0.00,0.00,0.00,0.00:";
  char *p4str= "1.1.1.1 11.11.11.13 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:1:0.00,0.00,0.00,0.00:;13.13.13.13:2:0.00,0.00,0.00,0.00:;5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.13:0:0.00,0.00,0.00,0.00:";

  struct path *p1 = path_create_str(p1str);
  struct path *p2 = path_create_str(p2str);
  struct path *p3 = path_create_str(p3str);
  struct path *p4 = path_create_str(p4str);

  // Event create
  struct path_changes *pc;
  pc = path_diff(p1, p2, 0);
  struct event* event = event_create(pc, path_dst(p1));
  path_pc_destroy(pc);

  if(event->num_groups != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->lcz_size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // Add intersecting paths
  struct intersecting_path* ipath;

  // --
  ipath = event_get_ipath(event, p1, p3);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p4);
  if(ipath->intersection_size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_destroy(event);
  path_destroy(p1);
  path_destroy(p2);
  path_destroy(p3);
  path_destroy(p4);

} /* }}} */

void test1() /* {{{ */
{
  printf("##### test-path 1 #####\n");

  char *p1str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
  char *p2str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|9.9.9.9:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
  char *p3str = "1.1.1.1 11.11.11.12 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:;13.13.13.13:1:0.00,0.00,0.00,0.00:;14.14.14.14:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.12:0:0.00,0.00,0.00,0.00:";
  char *p4str= "1.1.1.1 11.11.11.13 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:1:0.00,0.00,0.00,0.00:;13.13.13.13:2:0.00,0.00,0.00,0.00:;5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.13:0:0.00,0.00,0.00,0.00:";

  struct path *p1 = path_create_str(p1str);
  struct path *p2 = path_create_str(p2str);
  struct path *p3 = path_create_str(p3str);
  struct path *p4 = path_create_str(p4str);

  // Event create
  struct path_changes *pc;
  pc = path_diff(p1, p2, 0);
  struct event* event = event_create(pc, path_dst(p1));
  path_pc_destroy(pc);

  if(event->num_groups != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->lcz_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // Add intersecting paths
  struct intersecting_path* ipath;

  // --
  ipath = event_get_ipath(event, p1, p3);
  if(ipath->intersection_size != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p4);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_destroy(event);
  path_destroy(p1);
  path_destroy(p2);
  path_destroy(p3);
  path_destroy(p4);

} /* }}} */

void test2() /* {{{ */
{
  printf("##### test-path 2 #####\n");

  char *p1str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
  char *p2str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
  char *p3str = "1.1.1.1 11.11.11.12 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:;13.13.13.13:1:0.00,0.00,0.00,0.00:;14.14.14.14:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.12:0:0.00,0.00,0.00,0.00:";
  char *p4str= "1.1.1.1 11.11.11.13 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:1:0.00,0.00,0.00,0.00:;13.13.13.13:2:0.00,0.00,0.00,0.00:;5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.13:0:0.00,0.00,0.00,0.00:";
  char *p5str= "1.1.1.1 11.11.11.14 1 22.2.2.2:0:0.00,0.00,0.00,0.00:|23.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|212.12.12.12:1:0.00,0.00,0.00,0.00:;213.13.13.13:2:0.00,0.00,0.00,0.00:;25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|27.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.14:0:0.00,0.00,0.00,0.00:";

  struct path *p1 = path_create_str(p1str);
  struct path *p2 = path_create_str(p2str);
  struct path *p3 = path_create_str(p3str);
  struct path *p4 = path_create_str(p4str);
  struct path *p5 = path_create_str(p5str);

  // Event create
  struct path_changes *pc;
  pc = path_diff(p1, p2, 0);
  struct event* event = event_create(pc, path_dst(p1));
  path_pc_destroy(pc);

  if(event->num_groups != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->lcz_size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // Add intersecting paths
  struct intersecting_path* ipath;

  // --
  ipath = event_get_ipath(event, p1, p3);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  for(int i=0; i<30; i++){
    ipath = event_get_ipath(event, p1, p4);
    if(ipath->intersection_size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
    event_add_ipath(event, ipath);
  }

  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p5);
  if(ipath->intersection_size != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_destroy(event);
  path_destroy(p1);
  path_destroy(p2);
  path_destroy(p3);
  path_destroy(p4);
  path_destroy(p5);

} /* }}} */

void test3() /* {{{ */
{
  printf("##### test-path 3 #####\n");

  char *p1str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
  char *p2str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
  char *p3str = "1.1.1.1 11.11.11.12 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:;13.13.13.13:1:0.00,0.00,0.00,0.00:;14.14.14.14:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.12:0:0.00,0.00,0.00,0.00:";
  char *p4str = "1.1.1.1 11.11.11.13 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:;13.13.13.13:1:0.00,0.00,0.00,0.00:;14.14.14.14:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.13:0:0.00,0.00,0.00,0.00:";
  char *p5str= "1.1.1.1 11.11.11.14 1 22.2.2.2:0:0.00,0.00,0.00,0.00:|23.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|212.12.12.12:1:0.00,0.00,0.00,0.00:;213.13.13.13:2:0.00,0.00,0.00,0.00:;25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.14:0:0.00,0.00,0.00,0.00:";

  struct path *p1 = path_create_str(p1str);
  struct path *p2 = path_create_str(p2str);
  struct path *p3 = path_create_str(p3str);
  struct path *p4 = path_create_str(p4str);
  struct path *p5 = path_create_str(p5str);

  // Event create
  struct path_changes *pc;
  pc = path_diff(p1, p2, 0);
  struct event* event = event_create(pc, path_dst(p1));
  path_pc_destroy(pc);

  if(event->num_groups != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->lcz_size != 4) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // Add intersecting paths
  struct intersecting_path* ipath;

  // --
  ipath = event_get_ipath(event, p1, p3);
  if(ipath->intersection_size != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p4);
  if(ipath->intersection_size != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[0]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p5);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[0]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_destroy(event);
  path_destroy(p1);
  path_destroy(p2);
  path_destroy(p3);
  path_destroy(p4);
  path_destroy(p5);

} /* }}} */

void test4() /* {{{ */
{
  printf("##### test-path 4 #####\n");

  char *p1str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
  char *p2str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
  char *p3str = "1.1.1.1 11.11.11.12 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:;13.13.13.13:1:0.00,0.00,0.00,0.00:;14.14.14.14:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.12:0:0.00,0.00,0.00,0.00:";
  char *p4str = "1.1.1.1 11.11.11.13 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:;13.13.13.13:1:0.00,0.00,0.00,0.00:;14.14.14.14:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.13:0:0.00,0.00,0.00,0.00:";
  char *p5str= "1.1.1.1 11.11.11.14 1 22.2.2.2:0:0.00,0.00,0.00,0.00:|23.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|212.12.12.12:1:0.00,0.00,0.00,0.00:;213.13.13.13:2:0.00,0.00,0.00,0.00:;25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.14:0:0.00,0.00,0.00,0.00:";
  char *p6str= "1.1.1.1 11.11.11.15 1 22.2.2.2:0:0.00,0.00,0.00,0.00:|23.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|212.12.12.12:1:0.00,0.00,0.00,0.00:;213.13.13.13:2:0.00,0.00,0.00,0.00:;25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.14:0:0.00,0.00,0.00,0.00:";
  char *p7str= "1.1.1.1 11.11.11.16 1 22.2.2.2:0:0.00,0.00,0.00,0.00:|23.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|212.12.12.12:1:0.00,0.00,0.00,0.00:;213.13.13.13:2:0.00,0.00,0.00,0.00:;25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.14:0:0.00,0.00,0.00,0.00:";
  char *p8str= "1.1.1.1 11.11.11.17 1 22.2.2.2:0:0.00,0.00,0.00,0.00:|23.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|212.12.12.12:1:0.00,0.00,0.00,0.00:;213.13.13.13:2:0.00,0.00,0.00,0.00:;25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.14:0:0.00,0.00,0.00,0.00:";
  char *p9str= "1.1.1.1 11.11.11.18 1 22.2.2.2:0:0.00,0.00,0.00,0.00:|23.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|212.12.12.12:1:0.00,0.00,0.00,0.00:;213.13.13.13:2:0.00,0.00,0.00,0.00:;25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.14:0:0.00,0.00,0.00,0.00:";
  char *p10str= "1.1.1.1 11.11.11.19 1 22.2.2.2:0:0.00,0.00,0.00,0.00:|23.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|212.12.12.12:1:0.00,0.00,0.00,0.00:;213.13.13.13:2:0.00,0.00,0.00,0.00:;25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.14:0:0.00,0.00,0.00,0.00:";
  char *p11str= "1.1.1.1 11.11.11.110 1 22.2.2.2:0:0.00,0.00,0.00,0.00:|23.3.3.3:0:0.00,0.00,0.00,0.00:|24.4.4.4:0:0.00,0.00,0.00,0.00:|212.12.12.12:1:0.00,0.00,0.00,0.00:;213.13.13.13:2:0.00,0.00,0.00,0.00:;25.5.5.5:0:0.00,0.00,0.00,0.00:|26.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.14:0:0.00,0.00,0.00,0.00:";

  struct path *p1 = path_create_str(p1str);
  struct path *p2 = path_create_str(p2str);
  struct path *p3 = path_create_str(p3str);
  struct path *p4 = path_create_str(p4str);
  struct path *p5 = path_create_str(p5str);
  struct path *p6 = path_create_str(p6str);
  struct path *p7 = path_create_str(p7str);
  struct path *p8 = path_create_str(p8str);
  struct path *p9 = path_create_str(p9str);
  struct path *p10 = path_create_str(p10str);
  struct path *p11 = path_create_str(p11str);

  // Event create
  struct path_changes *pc;
  pc = path_diff(p1, p2, 0);
  struct event* event = event_create(pc, path_dst(p1));
  path_pc_destroy(pc);

  if(event->num_groups != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->lcz_size != 4) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // Add intersecting paths
  struct intersecting_path* ipath;

  // --
  ipath = event_get_ipath(event, p1, p3);
  if(ipath->intersection_size != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p4);
  if(ipath->intersection_size != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[0]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p5);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[0]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p6);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[0]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[1]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p7);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[0]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[1]->size != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p8);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[0]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[1]->size != 4) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p9);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[0]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[1]->size != 5) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p10);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[0]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[1]->size != 6) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  // --
  ipath = event_get_ipath(event, p1, p11);
  if(ipath->intersection_size != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_add_ipath(event, ipath);
  if(event->num_groups != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[0]->size != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
  if(event->groups[1]->size != 7) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

  event_destroy(event);
  path_destroy(p1);
  path_destroy(p2);
  path_destroy(p3);
  path_destroy(p4);
  path_destroy(p5);
  path_destroy(p6);
  path_destroy(p7);
  path_destroy(p8);
  path_destroy(p9);
  path_destroy(p10);
  path_destroy(p11);

} /* }}} */
