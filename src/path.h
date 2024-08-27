#ifndef __PATH_H__
#define __PATH_H__

#include <inttypes.h>

#define PATH_FLAG_NO_REACHABILITY (1<<0)

#define PATH_DIFF_FLAG_FIX_STARS (1<<1)
#define PATH_DIFF_FLAG_FILL_MISSING (1<<2)
#define PATH_DIFF_FLAG_IGNORE_BALANCERS (1<<3)

#define PATH_STR_BUF 65535

struct path;
struct pathhop;
struct iface;
struct pathdb;
struct path_lczs;

struct path * path_create_copy(const struct path *path);
struct path * path_create_str(const char *buf);
/* This is just as path_create_str, but returns an empty path to |dst| if there
 * is an error: */
struct path * path_create_str_safe(const char *buf, uint32_t dst);
void path_destroy(struct path *path);
void path_destroy_void(void *path);
/* the returned string is owned and should be freed by the caller. */
char * path_tostr(const struct path *p);
char * path_tohopstr(const struct path *p);
/* computes the number of disjoint changes in a path. */
struct path_lczs* path_diff(struct path *p1, struct path *p2, uint32_t diff_flags);
/* checks whether [p] agrees with [ip] at [ttl] with [flowid]. returns 1 if
 * there is a change and 0 otherwise. */
int path_check_change(const struct path *p, uint8_t ttl, uint8_t flowid,
		uint32_t ip);
int path_reach_dst(const struct path *p);

/* detect if path p has any ip from hop. returns the ip when a
 * overlap is found or UINT32_MAX if not. */							  
uint32_t path_hop_intersection(struct path *p, struct pathhop *hop);		

/* Local Change Zone handles. */						
void path_lczs_destroy(struct path_lczs *);	 
int* path_lczs_hops_old(struct path_lczs *,int); 
int path_lczs_len_old(struct path_lczs *,int);  
int* path_lczs_hops_new(struct path_lczs *,int); 
int path_lczs_len_new(struct path_lczs *,int);  
int path_lczs_num(struct path_lczs *);

uint32_t path_dst(const struct path *p);
uint32_t path_flags(const struct path *p);
const uint32_t * path_dstptr(const struct path *p);
struct timespec path_tstamp(const struct path *p);
int path_length(const struct path *p);
struct pavl_table * path_interfaces(const struct path *p);
/* [p]'s identifier (computed after calling pathdb_alias on [p]). */
int path_alias(const struct path *p);
void path_alias_set(struct path *p, int alias);
void path_fix_src(struct path *newpath, const struct path *oldpath);

struct iface * iface_create_copy(const struct iface *origin);
void iface_destroy(struct iface *iface);
void iface_destroy_void(void *vi, void *dummy);
int iface_cmp_ip(const void *v1, const void *v2);
int iface_cmp_ip_data(const void *v1, const void *v2, void *dummy);
int iface_cmp_ip_ttl_data(const void *v1, const void *v2, void *dummy);
char * iface_tostr(const struct iface *iface);
void iface_logd(unsigned verbosity, const struct iface *iface);
void iface_logl(unsigned verbosity, const struct iface *iface);

struct pathhop* path_get_pathhop(struct path *path,uint8_t ttl);

int iface_ttl(const struct iface *iface);
int iface_random_flowid(const struct iface *iface);
struct iface* iface_from_ip(struct path *p, uint32_t ip);
uint32_t iface_ip(struct iface *boruto);
void iface_update_tstamp(struct iface *iface, struct timespec tstamp);

/* this is a per-destination database of paths. it is used to associate a
 * unique identifier with a path. */
struct pathdb * pathdb_create(int max_aliases);
void pathdb_destroy(struct pathdb *db);
/* this function will copy [p] if it is not in the database and set the path's
 * identifier in [p]. */
void pathdb_alias(struct pathdb *db, struct path *p);
/* this function will return how many aliases we've seen to a dst. */
int pathdb_naliases(struct pathdb *db, uint32_t dst);
int path_length(const struct path *path);
int pathhop_star(const struct pathhop *h);
char * pathhop_tostr_short(const struct pathhop *h);
uint32_t pathhop_get_iface_ip_from_hop(struct pathhop *hop, int iface_num);
struct iface* pathhop_get_iface(struct pathhop *hop, int iface_num);
struct pathhop* pathhop_create_copy(const struct pathhop *h);
int pathhop_eq(const struct pathhop *h1,
		const struct pathhop *h2, uint32_t flags);
int pathhop_ttl(const struct pathhop *h);
int pathhop_contains_ip(const struct pathhop *h, uint32_t ip);
struct pathhop * pathhop_create_str(const char *cbuf,
		struct timespec tstamp, int ttl);
void pathhop_destroy(struct pathhop *h);

int pathhop_nifaces(struct pathhop *hop);

/* return the iface with the lowest time stamp. */
struct iface* pathhop_iffmin(struct pathhop *);

/* Returns a TTL to probe */
int path_next_ttl(struct path *, int);

#endif
