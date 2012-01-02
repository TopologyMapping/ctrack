#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "src/path.h"
#include "src/log.h"

void test1(void);

int main(int argc, char **argv)
{
	log_init(LOG_EXTRA, "test-pathdb.log", 1, 1024*1024*16);
	srand48(time(NULL));

	test1();

	log_destroy();
	exit(EXIT_SUCCESS);
}

void test1(void)
{
	printf("##### test-pathdb 1 #####\n");

	char *pstr1 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr2 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr3 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|13.13.13.13:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr4 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|14.14.14.14:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|6.6.6.6:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";
	char *pstr5 = "1.1.1.1 11.11.11.11 1 2.2.2.2:0:0.00,0.00,0.00,0.00:|3.3.3.3:0:0.00,0.00,0.00,0.00:|4.4.4.4:0:0.00,0.00,0.00,0.00:|5.5.5.5:0:0.00,0.00,0.00,0.00:|255.255.255.255:0:0.00,0.00,0.00,0.00:|11.11.11.11:0:0.00,0.00,0.00,0.00:";

	struct path *p1 = path_create_str(pstr1);
	struct path *p2 = path_create_str(pstr2);
	struct path *p3 = path_create_str(pstr3);
	struct path *p4 = path_create_str(pstr4);
	struct path *p5 = path_create_str(pstr5);
	
	struct pathdb *db = pathdb_create();
	
	pathdb_alias(db, p1);
	if(path_alias(p1) != 0) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	
	pathdb_alias(db, p2);
	if(path_alias(p2) != 0) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	char *rstr = path_tostr(p1);
	if(strcmp(rstr, pstr1)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	rstr = path_tostr(p2);
	if(strcmp(rstr, pstr2)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);

	pathdb_alias(db, p3);
	if(path_alias(p3) != 1) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	rstr = path_tostr(p1);
	if(strcmp(rstr, pstr1)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	
	pathdb_alias(db, p5);
	if(path_alias(p5) != 0) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	rstr = path_tostr(p1);
	if(strcmp(rstr, pstr1)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	rstr = path_tostr(p5);
	if(strcmp(rstr, pstr5)) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}
	free(rstr);
	
	pathdb_alias(db, p4);
	if(path_alias(p4) != 2) {
		printf("%s:%d:%s: fail\n", __FILE__, __LINE__, __func__);
	}

	path_destroy(p1);
	path_destroy(p2);
	path_destroy(p3);
	path_destroy(p4);
	path_destroy(p5);
	pathdb_destroy(db);
}
