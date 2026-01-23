#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "src/path.h"
#include "src/log.h"
#include "src/pavl.h"

#define NTESTS 5
#define MAXDSTS 1000
#define NPROBES (MAXDSTS*100L)

#define PATHFILE "test-path-input.txt"
#define LINELEN 4096

void test0(int argc, char **argv);
void test1(void);
void test2(void);
void test3(void);
void test4(void);
void test5(void);
void test6(void);
void test7(void);
void test8(void);
void test9(void);

int main(int argc, char **argv)
{
	log_init(LOG_EXTRA, "test-path.log", 1, 1024*1024*16);
	srand48(time(NULL));

	// test0(argc, argv);
	test1();
	test2();
	test3();
	test4();
	test5();
	test6();
	test7();
	test8();
	test9();

	log_destroy();
	exit(EXIT_SUCCESS);
}

void test0(int argc, char **argv) /* {{{ */
{
	FILE *fd = NULL;
	char line[LINELEN];
	printf("##### test-path 0 #####\n");
	if(argc > 1) fd = fopen(argv[1], "r");
	if(!fd) fd = fopen(PATHFILE, "r");
	if(!fd) goto out;
	while(fgets(line, LINELEN, fd)) {
		struct path *p = path_create_str(line);
		if(!p) continue;
		char *pstr = path_tostr(p);
		printf("%s\n", pstr);
		free(pstr);
		path_destroy(p);
	}
	fclose(fd);
	return;

	out:
	loge(LOG_FATAL, __FILE__, __LINE__);
	log_destroy();
	exit(EXIT_FAILURE);
} /* }}} */

void test1(void) /* {{{ */
{
	printf("##### test-path 1 #####\n");
	char *p1str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *p2str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *p3str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:;13.13.13.13:1:0.00,0.00,0.00,0.00:;14.14.14.14:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *p4str= "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:1:0.00,0.00,0.00,0.00:;13.13.13.13:2:0.00,0.00,0.00,0.00:;5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(p1str);
	struct path *p2 = path_create_str(p2str);
	struct path *p3 = path_create_str(p3str);
	struct path *p4 = path_create_str(p4str);

	struct path_lczs *pl = path_diff(p1, p1, 0);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	
	pl = path_diff(p1, p2, 0);
	if(path_lczs_num(pl)  != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	pl = path_diff(p1, p3, 0);
	if(path_lczs_num(pl)  != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	pl = path_diff(p1, p4, 0);
	if(path_lczs_num(pl)  != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	path_destroy(p1);
	path_destroy(p2);
	path_destroy(p3);
	path_destroy(p4);
} /* }}} */

void test2(void) /* {{{ */
{
	int r;
	printf("##### test-path 2 #####\n");
	char *pstr1 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.0,0.0,0.0,0.0:|3.3.3.3:0:0.0,0.0,0.0,0.0:;4.4.4.4:1:0.0,0.0,0.0,0.0:|5.5.5.5:0:0.0,0.0,0.0,0.0:;6.6.6.6:1:0.0,0.0,0.0,0.0:|7.7.7.7:0:0.0,0.0,0.0,0.0:;8.8.8.8:1:0.0,0.0,0.0,0.0:|11.11.11.11:0:0.0,0.0,0.0,0.0:";
	char *pstr2 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.0,0.0,0.0,0.0:|3.3.3.3:0:0.0,0.0,0.0,0.0:;4.4.4.4:1:0.0,0.0,0.0,0.0:|5.5.5.5:0:0.0,0.0,0.0,0.0:;6.6.6.6:1:0.0,0.0,0.0,0.0:|7.7.7.7:0:0.0,0.0,0.0,0.0:;8.8.8.8:1:0.0,0.0,0.0,0.0:|11.11.11.11:0:0.0,0.0,0.0,0.0:";
	char *pstr3 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.0,0.0,0.0,0.0:|3.3.3.3:1:0.0,0.0,0.0,0.0:;4.4.4.4:0:0.0,0.0,0.0,0.0:|5.5.5.5:0:0.0,0.0,0.0,0.0:;6.6.6.6:1:0.0,0.0,0.0,0.0:|7.7.7.7:0:0.0,0.0,0.0,0.0:;8.8.8.8:1:0.0,0.0,0.0,0.0:|11.11.11.11:0:0.0,0.0,0.0,0.0:";
	char *pstr4 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.0,0.0,0.0,0.0:|3.3.3.3:1:0.0,0.0,0.0,0.0:;4.4.4.4:0:0.0,0.0,0.0,0.0:|5.5.5.5:0:0.0,0.0,0.0,0.0:;6.6.6.6:1:0.0,0.0,0.0,0.0:|7.7.7.7:1:0.0,0.0,0.0,0.0:;8.8.8.8:0:0.0,0.0,0.0,0.0:|11.11.11.11:0:0.0,0.0,0.0,0.0:";
	char *pstr5 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.0,0.0,0.0,0.0:|13.13.13.13:0:0.0,0.0,0.0,0.0:;14.14.14.14:1:0.0,0.0,0.0,0.0:|5.5.5.5:0:0.0,0.0,0.0,0.0:;6.6.6.6:1:0.0,0.0,0.0,0.0:|7.7.7.7:1:0.0,0.0,0.0,0.0:;8.8.8.8:0:0.0,0.0,0.0,0.0:|11.11.11.11:0:0.0,0.0,0.0,0.0:";
	char *pstr6 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.0,0.0,0.0,0.0:|4.4.4.4:1:0.0,0.0,0.0,0.0:;3.3.3.3:0:0.0,0.0,0.0,0.0:|5.5.5.5:0:0.0,0.0,0.0,0.0:;6.6.6.6:1:0.0,0.0,0.0,0.0:|7.7.7.7:0:0.0,0.0,0.0,0.0:;8.8.8.8:1:0.0,0.0,0.0,0.0:|11.11.11.11:0:0.0,0.0,0.0,0.0:";

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);
	struct path *p3 = path_create_str(pstr3);
	struct path *p4 = path_create_str(pstr4);
	struct path *p5 = path_create_str(pstr5);
	struct path *p6 = path_create_str(pstr6);

	struct path_lczs *pl = path_diff(p1, p1, 0);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	pl = path_diff(p1, p2, 0);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	pl = path_diff(p1, p3, 0);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	pl = path_diff(p1, p4, 0);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	pl = path_diff(p1, p5, 0);
	if(path_lczs_num(pl) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	pl = path_diff(p1, p6, 0);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	path_destroy(p1);
	path_destroy(p2);
	path_destroy(p3);
	path_destroy(p4);
	path_destroy(p5);
	path_destroy(p6);
} /* }}} */

void test3(void) /* {{{ */
{
	int r;
	char *rstr;
	printf("##### test-path 3 #####\n");

	char *pstr1 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr3 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|13.13.13.13:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr4 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|15.15.15.15:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr5 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);
	struct path *p3 = path_create_str(pstr3);
	struct path *p4 = path_create_str(pstr4);
	struct path *p5 = path_create_str(pstr5);

	struct path_lczs *pl = path_diff(p1, p1, 0);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	
	pl = path_diff(p1, p2, PATH_DIFF_FLAG_FIX_STARS);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p1);
	if(strcmp(rstr, pstr2)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	path_destroy(p1);
	p1 = path_create_str(pstr1);
	
	pl = path_diff(p1, p3, PATH_DIFF_FLAG_FIX_STARS);
	if(path_lczs_num(pl) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p1);
	if(strcmp(rstr, pstr2)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	path_destroy(p1);
	p1 = path_create_str(pstr1);
	
	pl = path_diff(p1, p4, PATH_DIFF_FLAG_FIX_STARS);
	if(path_lczs_num(pl) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p1);
	if(strcmp(rstr, pstr2)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	path_destroy(p1);
	p1 = path_create_str(pstr1);
	
	pl = path_diff(p1, p5, PATH_DIFF_FLAG_FIX_STARS);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p1);
	if(strcmp(rstr, pstr2)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	rstr = path_tostr(p5);
	if(strcmp(rstr, pstr2)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);

	path_destroy(p1);
	path_destroy(p2);
	path_destroy(p3);
	path_destroy(p4);
	path_destroy(p5);
} /* }}} */

void test4(void) /* {{{ */
{
	int r;
	char *rstr;
	printf("##### test-path 4 #####\n");

	char *pstr1 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr3 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr4 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|16.16.16.16:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr5 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr6 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|14.14.14.14:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr7 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);
	struct path *p3 = path_create_str(pstr3);
	struct path *p4 = path_create_str(pstr4);
	struct path *p5 = path_create_str(pstr5);
	struct path *p6 = path_create_str(pstr6);
	struct path *p7 = path_create_str(pstr7);

	struct path_lczs *pl = path_diff(p1, p1, PATH_DIFF_FLAG_FIX_STARS);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	
	pl = path_diff(p1, p2, PATH_DIFF_FLAG_FIX_STARS);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p1);
	if(strcmp(rstr, pstr2)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	path_destroy(p1);
	p1 = path_create_str(pstr1);
	
	pl = path_diff(p1, p3, PATH_DIFF_FLAG_FIX_STARS);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p1);
	if(strcmp(rstr, pstr3)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	path_destroy(p1);
	p1 = path_create_str(pstr1);
	
	pl = path_diff(p1, p4, PATH_DIFF_FLAG_FIX_STARS);
	if(path_lczs_num(pl) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p1);
	if(strcmp(rstr, pstr2)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	path_destroy(p1);
	p1 = path_create_str(pstr1);
	
	pl = path_diff(p1, p5, PATH_DIFF_FLAG_FIX_STARS);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p1);
	if(strcmp(rstr, pstr5)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);

	pl = path_diff(p7, p6, PATH_DIFF_FLAG_FIX_STARS);
	if(path_lczs_num(pl) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p7);
	if(strcmp(rstr, pstr2)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);

	path_destroy(p1);
	path_destroy(p2);
	path_destroy(p3);
	path_destroy(p4);
	path_destroy(p5);
	path_destroy(p6);
	path_destroy(p7);
} /* }}} */

void test5(void) /* {{{ */
{
	int r;
	char *rstr;
	printf("##### test-path 5 #####\n");

	char *pstr1 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:";
	char *pstr3 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:";
	char *pstr4 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:";
	char *pstr5 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|13.13.13.13:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);
	struct path *p3 = path_create_str(pstr3);
	struct path *p4 = path_create_str(pstr4);
	struct path *p5 = path_create_str(pstr5);

	uint32_t flags = PATH_DIFF_FLAG_FIX_STARS | PATH_DIFF_FLAG_FILL_MISSING;

	struct path_lczs *pl = path_diff(p1, p2, flags);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p2);
	if(strcmp(rstr, pstr1)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	
	pl = path_diff(p1, p3, flags);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p3);
	if(strcmp(rstr, pstr1)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	
	pl = path_diff(p1, p4, flags);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p4);
	if(strcmp(rstr, pstr1)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	
	pl = path_diff(p1, p5, flags);
	if(path_lczs_num(pl) != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	rstr = path_tostr(p5);
	if(strcmp(rstr, pstr5)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);

	path_destroy(p1);
	path_destroy(p2);
	path_destroy(p3);
	path_destroy(p4);
	path_destroy(p5);
} /* }}} */

void test6(void) /* {{{ */
{
	char *rstr;
	printf("##### test-path 6 #####\n");

	char *pstr1 = "1.1.1.1 11.11.11.11 1 255.255.255.255:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:0|255.255.255.255:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.1 11.11.11.11 1";
	char *pstr3 = "0.0.0.0 11.11.11.11 1";

	char buf[256];
	char *star = "255.255.255.255:0:0.00,0.00,0.00,0.00:";
	sprintf(buf, "0.0.0.0 11.11.11.11 0 %s|%s|%s", star, star, star);

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(buf);

	rstr = path_tostr(p1);
	if(!strcmp(rstr, pstr2)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);

	rstr = path_tostr(p2);
	if(!strcmp(rstr, pstr3)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);

	struct pavl_table *ifaces = path_interfaces(p1);
	if(!(pavl_count(ifaces) == 1)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}

	ifaces = path_interfaces(p2);
	if(!(pavl_count(ifaces) == 1)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	
	path_destroy(p1);
	path_destroy(p2);
} /* }}} */

void test7(void) /* {{{ */
{
	printf("##### test-path 7 #####\n");
	char *p1str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:;11.11.11.11:1:0.00,0.00,0.00,0.00:";
	char *p2str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:;11.11.11.11:1:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(p1str);
	struct path *p2 = path_create_str(p2str);

	struct path_lczs *pl = path_diff(p1, p2, 0);
	if(path_lczs_num(pl) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	pl = path_diff(p1, p2, PATH_DIFF_FLAG_IGNORE_BALANCERS);
	if(path_lczs_num(pl) != 0) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	path_destroy(p1);
	path_destroy(p2);
} /* }}} */

void test8(void) /* {{{ */
{
	printf("##### test-path 8 #####\n");
	char *p1str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|7.7.7.7:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *p2str = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|12.12.12.12:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|8.8.8.8:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(p1str);
	struct path *p2 = path_create_str(p2str);

	struct path_lczs *pl = path_diff(p1, p2, 0);
	if(path_lczs_num(pl) != 2) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

	int *lcz_hops_old = path_lczs_hops_old(pl, 0);
	int lcz_len_old = path_lczs_len_old(pl, 0);
	if(lcz_len_old != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	if(lcz_hops_old[0] != 2 || lcz_hops_old[1] != 3 || lcz_hops_old[2] != 4) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

	lcz_hops_old = path_lczs_hops_old(pl, 1);
	lcz_len_old = path_lczs_len_old(pl, 1);
	if(lcz_len_old != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	if(lcz_hops_old[0] != 4 || lcz_hops_old[1] != 5 || lcz_hops_old[2] != 6) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);

	path_destroy(p1);
	path_destroy(p2);
} /* }}} */


void test9(void) /* {{{ */
{
	printf("##### test-path 9 #####\n");
	char *p1str = "1.1.1.1 11.11.11.11 1 255.255.255.255:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:";
	char *p2str = "1.1.1.1 11.11.11.11 1 255.255.255.255:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(p1str);
	struct path *p2 = path_create_str(p2str);

	uint32_t flags = PATH_DIFF_FLAG_FIX_STARS | PATH_DIFF_FLAG_FILL_MISSING;

	struct path_lczs *pl = path_diff(p1, p2, flags);
	if(path_lczs_num(pl) != 1) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);

	int *lcz_hops_old = path_lczs_hops_old(pl, 0);
	int lcz_len_old = path_lczs_len_old(pl, 0);
	if(lcz_len_old != 4) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	if(lcz_hops_old[0] != 0 || lcz_hops_old[3] != 3) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	if(path_get_pathhop(p1, 3) != NULL) printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	path_lczs_destroy(pl);
	path_destroy(p1);
	path_destroy(p2);
} /* }}} */