#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <arpa/inet.h>
#include <assert.h>
#include <errno.h>

#include "timespec.h"
#include "log.h"
#include "pavl.h"
#include "map.h"
#include "dlist.h"
#include "path.h"


/*****************************************************************************
 * static declarations
 ****************************************************************************/
struct path {
    uint32_t src;
    uint32_t dst;
    struct timespec tstamp;
    struct pathhop **hops;
    struct pavl_table *ifaces;
    uint32_t flags; 
    int length; 
    int alias; 
};

struct pathhop {
    struct timespec tstamp; 
    struct iface **ifaces;
    int nifaces; 
    int ttl; 
};
struct iface {
    uint32_t ip;
    struct timespec tstamp; 
    int *flowids;
    float rttmin; /* all rtt were double*/
    float rttavg;
    float rttmax;
    float rttvar;
    char *flags; 
    int ttl; 
    int nflowids; 
};

struct pathdb {
    int max_aliases;
    struct pavl_map *dst2entry;
};
struct pathentry {
    uint32_t dst;
    int maxalias;
    struct dlist *dl;
};

struct path_changes{      
    int *hops_changes_old;
    int num_hops_changes_old; 
    int *hops_changes_new;
    int num_hops_changes_new; 
    int gross_changes;   
};                        

/* This function returns the TTL of a 'ip' in the path 'p'.
 * Returns UINT8_MAX if path 'p' does not contains 'ip'. */
static uint8_t path_get_ttl(const struct path *p, uint32_t ip);
static void path_update_changes(int start_ttl_old, int end_ttl_old,
    int start_ttl_new, int end_ttl_new, struct path_changes *ttls_changed);

static void path_diff_fix_branch_join(struct path *p1, struct path *p2, 
        int *i1, int *i2, int *j1, int *j2);
static void path_check_reachability(struct path *p);
static void path_remove_end_stars(struct path *p);
static void path_set_hop(struct path *p, int ttl, struct pathhop *h);
static void path_add_ifaces(struct path *p, const struct pathhop *h);
static void path_diff_fill_missing(struct path *p1, struct path *p2, int ttl);
static void path_diff_join(const struct path *p1, const struct path *p2,
        int oi, int ni, int *oj, int *nj, uint32_t flags);
static void path_diff_fix_stars(struct path *p1, struct path *p2,
        int *i1, int *i2, int *j1, int *j2, uint32_t flags);
static int path_diff_fix_stars_1hop(struct path *p1,
        struct path *p2, int i1, int i2, int j1, int j2);

static struct pathhop * pathhop_create_copy(const struct pathhop *h);
static struct pathhop * pathhop_create_str(const char *cbuf,
        struct timespec tstamp, int ttl);
static void pathhop_destroy(struct pathhop *h);
static char * pathhop_tostr(const struct pathhop *h);
static int pathhop_contains_ip(const struct pathhop *h, uint32_t ip);
static int pathhop_eq(const struct pathhop *h1,
        const struct pathhop *h2, uint32_t flags);
static void pathhop_dst_first(struct pathhop *h, uint32_t dst);

static struct iface * iface_create(uint32_t dst, uint8_t ttl);
static struct iface *iface_create_str(const char *buf,
        struct timespec tstamp, int ttl);
static int iface_cmp_ip_qsort(const void *v1, const void *v2);
struct pathentry * pathdb_init_dst(struct pathdb *db, uint32_t dst);
void pathdb_free_dst2entry(void *dst, void *entry, void *dummy);
int pathdb_cmp_path(void *p1, void *p2, void *dummy);

struct pathentry *pathdb_entry_create(uint32_t dst);
void pathdb_entry_destroy(struct pathentry *entry);

/*****************************************************************************
 * public implementations
 ****************************************************************************/
struct path * path_create_copy(const struct path *path) /* {{{ */
{
    struct path *newp = malloc(sizeof(struct path));
    if(!newp) logea(__FILE__, __LINE__, NULL);
    newp->src = path->src;
    newp->dst = path->dst;
    newp->length = path->length;
    newp->tstamp = path->tstamp;
    newp->flags = path->flags;
    newp->alias = path->alias;

    newp->hops = malloc(newp->length*sizeof(struct pathhop *));
    if(!newp->hops) logea(__FILE__, __LINE__, NULL);
    newp->ifaces = pavl_create(iface_cmp_ip_data, NULL, NULL);
    if(!newp->ifaces) logea(__FILE__, __LINE__, "pavl_create failed");

    for(int i = 0; i < newp->length; i++) {
        newp->hops[i] = pathhop_create_copy(path->hops[i]);
        if(!newp->hops[i]) logea(__FILE__, __LINE__, "unreachable");
        path_add_ifaces(newp, newp->hops[i]);
    }
    return newp;
} /* }}} */

struct path * path_create_str(const char *buf) /* {{{ */
{
    struct path *p;
    char src[80], dst[80], hstr[9128];
    long tvsec;
    int r;

    p = malloc(sizeof(struct path));
    if(!p) logea(__FILE__, __LINE__, NULL);

    p->tstamp.tv_sec = 0;
    p->tstamp.tv_nsec = 0;
    p->hops = NULL;
    p->length = 0;
    p->flags = 0;
    p->alias = -1;
    p->ifaces = pavl_create(iface_cmp_ip_data, NULL, NULL);
    if(!p->ifaces) logea(__FILE__, __LINE__, "pavl_create failed");

    r = sscanf(buf, "%79s %79s %ld %9127s\n", src, dst, &tvsec, hstr);
    if(r < 4) goto out_ifaces;
    
    hstr[9127] = '\0';
    p->tstamp.tv_sec = (time_t)tvsec;
    if(!inet_pton(AF_INET, src, &p->src)) goto out_ifaces;
    if(!inet_pton(AF_INET, dst, &p->dst)) goto out_ifaces;

    {
        struct pathhop * hops[256];
        char *curr;
        char *ptr = hstr;
        for(curr = strsep(&ptr, "|"); curr; curr = strsep(&ptr, "|")) {
            hops[p->length] = pathhop_create_str(curr, p->tstamp,
                    p->length);
            if(!hops[p->length]) continue;
            path_add_ifaces(p, hops[p->length]);
            p->length++;
        }
        p->hops = malloc(p->length * sizeof(struct pathhop *));
        if(!p->hops) goto out_ifaces;
        memcpy(p->hops, hops, p->length * sizeof(struct pathhop *));
    }
    
    path_check_reachability(p);

    return p;

    out_ifaces:
    loge(LOG_DEBUG, __FILE__, __LINE__);
    logd(LOG_DEBUG, "path could not be parsed. line [%s]\n", buf);
    pavl_destroy(p->ifaces, NULL);
    free(p);
    return NULL;
} /* }}} */

struct path * path_create_str_safe(const char *buf, uint32_t dst) /* {{{ */
{
    struct path *p = path_create_str(buf);
    if(p) return p;
    char *star = "255.255.255.255:0:0.00,0.00,0.00,0.00:";
    char aux[1024];
    char addr[INET_ADDRSTRLEN] = "0.0.0.0";
    inet_ntop(AF_INET, &dst, addr, INET_ADDRSTRLEN);
    sprintf(aux, "0.0.0.0 %s 0 %s|%s|%s", addr, star, star, star);
    return path_create_str(aux);
} /* }}} */

void path_destroy(struct path *p) /* {{{ */
{
    int i;
    pavl_destroy(p->ifaces, iface_destroy_void);
    for(i = 0; i < p->length; i++) pathhop_destroy(p->hops[i]);
    free(p->hops);
    free(p);
} /* }}} */

void path_destroy_void(void *p) /* {{{ */
{
    path_destroy(p);
} /* }}} */

char * path_tostr(const struct path *p) /* {{{ */
{
    char src[INET_ADDRSTRLEN], dst[INET_ADDRSTRLEN];

    if(!inet_ntop(AF_INET, &p->src, src, INET_ADDRSTRLEN)) goto out;
    if(!inet_ntop(AF_INET, &p->dst, dst, INET_ADDRSTRLEN)) goto out;

    char *hstr = path_tohopstr(p);
    char *buf = malloc(PATH_STR_BUF);
    if(!buf) logea(__FILE__, __LINE__, NULL);
    snprintf(buf, PATH_STR_BUF, "%s %s %d %s", src, dst,
            (int)p->tstamp.tv_sec, hstr);
    free(hstr);
    return buf;

    out:
    loge(LOG_DEBUG, __FILE__, __LINE__);
    return NULL;
} /* }}} */

char * path_tohopstr(const struct path *p) /* {{{ */
{
    char *hstr;

    if(p->length > 0) {
        int i, bufsz;
        hstr = malloc(PATH_STR_BUF);
        if(!hstr) logea(__FILE__, __LINE__, NULL);
        hstr[0] = '\0';
        bufsz = PATH_STR_BUF - 1;
        for(i = 0; i < p->length; i++) {
            char *s = pathhop_tostr(p->hops[i]);
            strncat(hstr, s, bufsz);
            bufsz -= strlen(s);
            free(s);
            bufsz = (bufsz < 0) ? 0 : bufsz;
            strncat(hstr, "|", bufsz);
            bufsz--;
            bufsz = (bufsz < 0) ? 0 : bufsz;
        }
        assert(*(strchr(hstr, '\0') - 1) == '|');
        *(strchr(hstr, '\0') - 1) = '\0'; /* remove trailing pipe */
    } else {
        hstr = malloc(1);
        if(!hstr) logea(__FILE__, __LINE__, NULL);
        *hstr = '\0';
    }

    return hstr;
} /* }}} */

struct path_changes* path_diff(struct path *p1, struct path *p2, /* {{{ */
    uint32_t flags) 
{

    /* Initialize struct that stores changes in p1. */
    struct path_changes *pc = (struct path_changes*)
        malloc(sizeof(struct path_changes));
    pc->hops_changes_old = NULL;
    pc->num_hops_changes_old = 0;
    pc->hops_changes_new = NULL;
    pc->num_hops_changes_new = 0;
    pc->gross_changes = 0;

    int i1, i2;
    /* we allow p1->src to be zero in case paristr crashed: */
    assert(p1->src == 0 || p2->src == 0 || p1->src == p2->src);
    assert(p1->dst == p2->dst);

    for(i1 = 0, i2 = 0; i1 < p1->length && i2 < p2->length; i1++, i2++) {
        int j1, j2;
        if(pathhop_eq(p1->hops[i1], p2->hops[i2], flags)) continue;
        path_diff_join(p1, p2, i1, i2, &j1, &j2, flags);
        if(flags & PATH_DIFF_FLAG_FIX_STARS) {
            path_diff_fix_stars(p1, p2, &i1, &i2, &j1, &j2, flags);
        }

        if(j1 > i1 || j2 > i2){
            i1--; i2--; // include branch
            path_diff_fix_branch_join(p1, p2, &i1, &i2, &j1, &j2);
            path_update_changes(i1, j1, i2, j2, pc);
            pc->gross_changes++;
        }
        i1 = j1-1; /* i1 is incremented by the for loop */
        i2 = j2-1;
    }

    if(flags & PATH_DIFF_FLAG_FILL_MISSING && pc->gross_changes == 0) {
        assert(i1 == i2);
        path_diff_fill_missing(p1, p2, i1);
    } else if(i1 != p1->length || i2 != p2->length) {
        path_update_changes(i1-1, p1->length, i2-1, p2->length, pc);
        pc->gross_changes++;
    }

    return pc;
} /* }}} */

int path_check_change(const struct path *p, uint8_t ttl, /* {{{ */
        uint8_t flowid, uint32_t ip, uint32_t *curr_ip)
{
    
    *curr_ip = ip;

    struct pathhop *hop = ttl < p->length ? p->hops[ttl] : NULL;

    char addr[INET_ADDRSTRLEN];
    if(!inet_ntop(AF_INET, &ip, addr, INET_ADDRSTRLEN)) goto out;

    char *hopstr = hop ? pathhop_tostr(hop) : strdup("NULL");
    if(!hopstr) goto out;
    logd(LOG_EXTRA, "%s: ip=%s hop=%s\n", __func__, addr, hopstr);
    free(hopstr);

    if(ip == UINT32_MAX) return 0; /* no information in probe */
    if(hop == NULL) return 1; /* path has grown */
    if(pathhop_star(hop)) return 0; /* anything goes */

    for(int i = 0; i < hop->nifaces; i++) {
        struct iface *iface = hop->ifaces[i];
        if(iface->ip == ip) {
            return 0;
            /* The following can be used to also check if [iface]
             * contains [flowid]. It's commented out because we
             * are not sure if flowids are stable over time or if
             * the confirm module is sending the same flowids
             * that paris-traceroute is sending.
            for(int j = 0; j < iface->nflowids; j++) {
                if(iface->flowids[j] == flowid) return 0;
            }
            logd(LOG_INFO, "%s: change due to flowid\n", __func__);
             */
        }
    }

    /* We are getting just one IP from interface*/
    struct iface *iface = hop->ifaces[0];
    *curr_ip = iface->ip;
    return 1;

    out:
    loge(LOG_DEBUG, __FILE__, __LINE__);
    return -1;
} /* }}} */

uint8_t path_detect_overlap(struct path *p, struct pathhop *hop) { /* {{{ */
    
    for(int j = 0; j < hop->nifaces; j++) {
        struct iface *iface = hop->ifaces[j];
        uint8_t ttl = path_get_ttl(p, iface->ip);
        if (!(ttl == UINT8_MAX)) return ttl;
    }
    return UINT8_MAX;
} /* }}} */

uint32_t path_dst(const struct path *p) { return p->dst; }
const uint32_t * path_dstptr(const struct path *p) { return &p->dst; }
struct timespec path_tstamp(const struct path *p) { return p->tstamp; }
struct pavl_table * path_interfaces(const struct path *p) { return p->ifaces; }
int path_alias(const struct path *p) { return p->alias; }
void path_alias_set(struct path *p, int alias) { p->alias = alias; }
void path_fix_src(struct path *newpath, const struct path *oldpath) {
    newpath->src = oldpath->src;
}
int path_length(const struct path *path) { return path->length; }

/* Path changes handlers*/
struct pathhop* path_get_pathhop(struct path *path, uint8_t ttl) {
    return (ttl < path->length) ? path->hops[ttl] : NULL;
}
int* path_pc_changes_old(struct path_changes *pc) { return pc->hops_changes_old; }
int path_pc_num_changes_old(struct path_changes *pc) {return pc->num_hops_changes_old;}
int* path_pc_changes_new(struct path_changes *pc) { return pc->hops_changes_new; }
int path_pc_num_changes_new(struct path_changes *pc) {return pc->num_hops_changes_new;}
int path_pc_gross_changes(struct path_changes *pc) { return pc->gross_changes;}

/*****************************************************************************
 * static implementations
 ****************************************************************************/

static void path_diff_fix_branch_join(struct path *p1, struct path *p2, 
        int *i1, int *i2, int *j1, int *j2){
    while(*i1 >= 0 && *i2 >= 0 && pathhop_star(p1->hops[*i1]) && 
        pathhop_star(p2->hops[*i2])) {
        (*i1)--; (*i2)--;
    }
    while(*j1 < p1->length && *j2 < p2->length && pathhop_star(p1->hops[*j1]) && 
        pathhop_star(p2->hops[*j2])) {
        (*j1)++; (*j2)++;
    }
    if(*i1 < 0) *i1 = 0;
    if(*i2 < 0) *i2 = 0;
    if(*j1 >= p1->length) *j1 = p1->length;
    if(*j2 >= p2->length) *j2 = p2->length;

}

static uint8_t path_get_ttl(const struct path *p, uint32_t ip) /* {{{ */
{
    struct iface *iface_target = pavl_find(p->ifaces,&ip); 
    return iface_target != NULL ? iface_ttl(iface_target) : UINT8_MAX;
} /* }}} */

static void path_update_changes(int start_ttl_old, int end_ttl_old, /* {{{ */
        int start_ttl_new, int end_ttl_new, struct path_changes *pc)
{
    int ttl;// -1 = source 
    int* hops_changes;

    // Old
    hops_changes = (int*)realloc(pc->hops_changes_old,            
        (pc->num_hops_changes_old+end_ttl_old-start_ttl_old+2)*sizeof(int));
    if(!hops_changes) goto out_old;
    pc->hops_changes_old = hops_changes;                              

    for(ttl = start_ttl_old; ttl <= end_ttl_old; ttl++){      
        pc->hops_changes_old[pc->num_hops_changes_old] = ttl;
        pc->num_hops_changes_old++;                      
    }                                                

    // Delimiter
    pc->hops_changes_old[pc->num_hops_changes_old] = -4;    
    pc->num_hops_changes_old++;

    // New
    hops_changes = (int*)realloc(pc->hops_changes_new,            
        (pc->num_hops_changes_new+end_ttl_new-start_ttl_new+2)*sizeof(int));
    if(!hops_changes) goto out_new;
    pc->hops_changes_new = hops_changes;                              

    for(ttl = start_ttl_new; ttl <= end_ttl_new; ttl++){      
        pc->hops_changes_new[pc->num_hops_changes_new] = ttl;
        pc->num_hops_changes_new++;                      
    }                                                
    
    // Delimiter
    pc->hops_changes_new[pc->num_hops_changes_new] = -4;    
    pc->num_hops_changes_new++;    

    return;                                          

    out_old:                                          
    pc->hops_changes_old = NULL;                      
    logd(LOG_DEBUG,"Cannot realloc hops_changes_old");
    return;

    out_new:                                          
    pc->hops_changes_new = NULL;                      
    logd(LOG_DEBUG,"Cannot realloc hops_changes_new");
    return;


} /* }}} */

static void path_diff_join(const struct path *p1, /* {{{ */
        const struct path *p2,
        int oi, int ni, int *oj, int *nj, uint32_t flags)
{
    int noi, nni;
    for(nni = ni; nni < p2->length; nni++) {
        if(pathhop_star(p2->hops[nni])) continue;
        for(noi = oi; noi < p1->length; noi++) {
            if(pathhop_eq(p1->hops[noi], p2->hops[nni], flags)) {
                *oj = noi;
                *nj = nni;
                return;
            }
        }
    }
    assert(!(flags & PATH_DIFF_FLAG_IGNORE_BALANCERS) ||
            p1->flags & PATH_FLAG_NO_REACHABILITY ||
            p2->flags & PATH_FLAG_NO_REACHABILITY);
    *oj = p1->length;
    *nj = p2->length;
} /* }}} */

static void path_diff_fix_stars(struct path *p1, struct path *p2, /* {{{ */
        int *i1, int *i2, int *j1, int *j2, uint32_t flags)
{
    int i, j, threshold;
    threshold = (*j1 - *i1 < *j2 - *i2) ? *j1 - *i1 : *j2 - *i2;
    for(i = 0; i < threshold; i++) {
        if(!path_diff_fix_stars_1hop(p1, p2, *i1+i, *i2+i, *j1, *j2)) {
            break;
        }
    }
    *i1 += i;
    *i2 += i;
    threshold = (*j1 - *i1 < *j2 - *i2) ? *j1 - *i1 : *j2 - *i2;
    for(j = 0; j < threshold; j++) {
        int ttl1 = *j1 - j - 1;
        int ttl2 = *j2 - j - 1;
        if(!path_diff_fix_stars_1hop(p1, p2, ttl1, ttl2, *j1, *j2)) {
            break;
        }
    }
    *j1 -= j;
    *j2 -= j;

    assert(*i1 <= *j1 && *i2 <= *j2);
    path_check_reachability(p1);
    path_check_reachability(p2);
} /* }}} */

static int path_diff_fix_stars_1hop(struct path *p1, /* {{{ */
        struct path *p2, int i1, int i2, int j1, int j2)
{
    struct pathhop *h1, *h2, *srch, *newh;
    struct path *starp;
    int stari, starj;

    h1 = p1->hops[i1];
    h2 = p2->hops[i2];
    if(pathhop_star(h1) && pathhop_star(h2)) return 1;
    if(!pathhop_star(h1) && !pathhop_star(h2)) return 0;

    if(pathhop_star(h1)) {
        starp = p1;
        stari = i1;
        starj = j1;
        srch = h2;
    } else {
        starp = p2;
        stari = i2;
        starj = j2;
        srch = h1;
    }

    /* not fixing with load balancer: */
    if(srch->nifaces > 1) return 0;
    /* not fixing with interface already in another hop: */
    if(pavl_find(starp->ifaces, srch->ifaces[0])) return 0;
    /* not fixing with dst if it's not the last hop in the path: */
    if(srch->ifaces[0]->ip == starp->dst && stari+1 != starj) return 0;

    newh = pathhop_create_copy(srch);
    path_set_hop(starp, stari, newh);
    return 1;
} /* }}} */

static void path_diff_fill_missing(struct path *p1, /* {{{ */
        struct path *p2, int ttl)
{
    struct path *shorter, *longer;
    struct pathhop **hops;
    assert(ttl == p1->length || ttl == p2->length);

    shorter = (p1->length < p2->length) ? p1 : p2;
    longer = (p1->length < p2->length) ? p2 : p1;

    hops = malloc(longer->length * sizeof(struct pathhop *));
    if(!hops) logea(__FILE__, __LINE__, NULL);
    memset(hops, 0, longer->length * sizeof(struct pathhop *));
    memcpy(hops, shorter->hops, shorter->length*sizeof(struct pathhop *));
    free(shorter->hops);
    shorter->hops = hops;
    shorter->length = longer->length;

    for(; ttl < longer->length; ttl++) {
        struct pathhop *newh;
        newh = pathhop_create_copy(longer->hops[ttl]);
        path_set_hop(shorter, ttl, newh);
    }

    return;
} /* }}} */

static void path_check_reachability(struct path *p) /* {{{ */
{
    path_remove_end_stars(p);
    struct pathhop *last = (p->length > 0) ? p->hops[p->length-1] : NULL;
    if(last && pathhop_contains_ip(last, p->dst)) {
        p->flags &= ~PATH_FLAG_NO_REACHABILITY;
        /* asymmetric load balancers may put extra IPs on the last hop
         * in a path. this is to ensure we can path_diff_join two
         * different paths with reachability.  */
        pathhop_dst_first(last, p->dst);
    } else {
        p->flags |= PATH_FLAG_NO_REACHABILITY;
        /* not scheduling probes where we dont't measure them: */
        if(p->length >= 30) return;
        /* otherwise check for incrase in path length: */
        struct iface *dstif = iface_create(p->dst, p->length);
        struct iface *oldif = pavl_insert(p->ifaces, dstif);
        if(oldif) iface_destroy(dstif);
    }
} /* }}} */

static void path_set_hop(struct path *p, int ttl, struct pathhop *h) /* {{{ */
{
    assert(p->hops[ttl] == NULL || pathhop_star(p->hops[ttl]));
    path_add_ifaces(p, h);
    /* no path_del_ifaces because current hop is either NULL or a STAr */
    if(p->hops[ttl]) pathhop_destroy(p->hops[ttl]);
    p->hops[ttl] = h;
} /* }}} */

static void path_add_ifaces(struct path *p, const struct pathhop *h) /* {{{ */
{
    int i;
    if(pathhop_star(h)) return;
    for(i = 0; i < h->nifaces; i++) {
        struct iface *newif = iface_create_copy(h->ifaces[i]);
        struct iface *oldif = pavl_insert(p->ifaces, newif);
        if(oldif) iface_destroy(newif);
    }
} /* }}} */

static void path_remove_end_stars(struct path *p) /* {{{ */
{
    while(p->length > 0 && pathhop_star(p->hops[p->length-1])) {
        pathhop_destroy(p->hops[p->length-1]);
        p->length--;
    }
} /* }}} */

void path_pc_destroy(struct path_changes *pc){ /* {{{ */
    if(pc->hops_changes_old) free(pc->hops_changes_old);        
    free(pc);                                           
} /* }}} */                                             

/*****************************************************************************
 * pathhop implementations
 ****************************************************************************/
static struct pathhop * pathhop_create_copy(const struct pathhop *h) /* {{{ */
{
    int i;
    struct pathhop *newh;

    newh = malloc(sizeof(struct pathhop));
    if(!newh) logea(__FILE__, __LINE__, NULL);

    newh->tstamp = h->tstamp;
    
    newh->ttl = h->ttl;
    newh->nifaces = h->nifaces;
    newh->ifaces = malloc(newh->nifaces * sizeof(struct iface *));
    if(!newh->ifaces) logea(__FILE__, __LINE__, NULL);
    for(i = 0; i < newh->nifaces; i++) {
        newh->ifaces[i] = iface_create_copy(h->ifaces[i]);
    }
    return newh;
} /* }}} */

static struct pathhop * pathhop_create_str(const char *cbuf, /* {{{ */
        struct timespec tstamp, int ttl)
{
    struct pathhop *hop;
    struct iface * ifaces[256]; /* Widest balancer seen is 32. */
    char *ifs, *buf, *ptr;
    int i;

    buf = strdup(cbuf);
    if(!buf) logea(__FILE__, __LINE__, NULL);
    ptr = buf;

    hop = malloc(sizeof(struct pathhop));
    if(!hop) logea(__FILE__, __LINE__, NULL);

    hop->tstamp = tstamp; 
    hop->ttl = ttl;
    hop->nifaces = 0;
    for(ifs = strsep(&ptr, ";"); ifs; ifs = strsep(&ptr, ";")){
        ifaces[hop->nifaces] = iface_create_str(ifs, tstamp, ttl);
        if(!ifaces[hop->nifaces]) goto out_ifaces;
        hop->nifaces++;
    }

    hop->ifaces = malloc(hop->nifaces * sizeof(struct iface *));
    if(!hop->ifaces) logea(__FILE__, __LINE__, NULL);
    memcpy(hop->ifaces, ifaces, hop->nifaces * sizeof(struct iface *));
    qsort(hop->ifaces, hop->nifaces, sizeof(struct iface *),
            iface_cmp_ip_qsort);

    free(buf);

    return hop;

    out_ifaces:
    loge(LOG_FATAL, __FILE__, __LINE__);
    for(i = 0; i < hop->nifaces; i++) iface_destroy(ifaces[i]);
    free(hop);
    free(buf);
    return NULL;
} /* }}} */

static void pathhop_destroy(struct pathhop *h) /* {{{ */
{
    int i;
    for(i = 0; i < h->nifaces; i++) iface_destroy(h->ifaces[i]);
    free(h->ifaces);
    free(h);
} /* }}} */

static char * pathhop_tostr(const struct pathhop *h) /* {{{ */
{
    char *buf;
    int i, bufsz;

    buf = malloc(PATH_STR_BUF);
    if(!buf) logea(__FILE__, __LINE__, NULL);
    buf[0] = '\0';
    bufsz = PATH_STR_BUF - 1;

    for(i = 0; i < h->nifaces; i++) {
        char *istr = iface_tostr(h->ifaces[i]);
        if(!istr) break;
        strncat(buf, istr, bufsz);
        bufsz -= strlen(istr);
        free(istr);
        if(bufsz <= 0) goto out_bufsz;
        strncat(buf, ";", bufsz);
        bufsz -= 1;
        if(bufsz <= 0) goto out_bufsz;
    }

    if(strlen(buf) > 0) {
        assert(*(strchr(buf, '\0') - 1) == ';');
        *(strchr(buf, '\0') - 1) = '\0'; /* rm trailing semicolon */
    }
    return buf;

    out_bufsz:
    logd(LOG_WARN, "%s:%d: bufsz == 0.\n", __FILE__, __LINE__);
    sprintf(buf, "255.255.255.255:0:0.00,0.00,0.00,0.00:");
    return buf;
} /* }}} */

static int pathhop_contains_ip(const struct pathhop *h, uint32_t ip) /* {{{ */
{
    int i;
    for(i = 0; i < h->nifaces; i++) {
        if(h->ifaces[i]->ip == ip) return 1;
    }
    return 0;
} /* }}} */

static int pathhop_eq(const struct pathhop *h1, /* {{{ */
        const struct pathhop *h2, uint32_t flags)
{
    if(flags & PATH_DIFF_FLAG_IGNORE_BALANCERS) {
        return h1->ifaces[0]->ip == h2->ifaces[0]->ip;
    } else {
        int i;
        if(h1->nifaces != h2->nifaces) return 0;
        for(i = 0; i < h1->nifaces; i++) {
            if(h1->ifaces[i]->ip != h2->ifaces[i]->ip) return 0;
        }
    }
    return 1;
} /* }}} */

int pathhop_star(const struct pathhop *h) /* {{{ */
{
    if(h->nifaces > 1) return 0;
    if(h->ifaces[0]->ip != UINT32_MAX) return 0;
    return 1;
} /* }}} */

static void pathhop_dst_first(struct pathhop *h, uint32_t dst) /* {{{ */
{
    assert(pathhop_contains_ip(h, dst));
    int di = 0;
    /* why, god, why is search.h so useless? */
    for(; di < h->nifaces && h->ifaces[di]->ip != dst; di++);
    assert(di < h->nifaces);

    struct iface *tmp = h->ifaces[0];
    h->ifaces[0] = h->ifaces[di];
    h->ifaces[di] = tmp;

    qsort(h->ifaces+1, h->nifaces-1, sizeof(struct iface *),
            iface_cmp_ip_qsort);
} /* }}} */

/*****************************************************************************
 * iface implementations
 ****************************************************************************/
struct iface * iface_create(uint32_t dst, uint8_t ttl) /* {{{ */
{
    struct iface *iface;
    iface = iface_create_str("255.255.255.255:0:0.0,0.0,0.0,0.0:",
            (struct timespec){ 0, 0 }, ttl);
    iface->ip = dst;
    return iface;
} /* }}} */

struct iface * iface_create_copy(const struct iface *orig) /* {{{ */
{
    struct iface *iface = malloc(sizeof(struct iface));
    if(!iface) logea(__FILE__, __LINE__, NULL);
    memcpy(iface, orig, sizeof(struct iface));
    iface->flowids = malloc(iface->nflowids*sizeof(int));
    if(!iface->flowids) logea(__FILE__, __LINE__, NULL);
    memcpy(iface->flowids, orig->flowids, iface->nflowids*sizeof(int));
    if(orig->flags) iface->flags = strdup(orig->flags);
    return iface;
} /* }}} */

void iface_destroy(struct iface *iface) /* {{{ */
{
    if(iface->flags) free(iface->flags);
    free(iface->flowids);
    free(iface);
} /* }}} */

void iface_destroy_void(void *vi, void *dummy) /* {{{ */
{
    iface_destroy(vi);
} /* }}} */

char * iface_tostr(const struct iface *iface) /* {{{ */
{
    char flowids[1024], addr[INET_ADDRSTRLEN];
    char *buf;
    int i, bufsz;

    if(!inet_ntop(AF_INET, &iface->ip, addr, INET_ADDRSTRLEN)) goto out;

    flowids[0] = '\0';
    bufsz = 1024-1;
    for(i = 0; i < iface->nflowids; i++) {
        char id[80];
        id[0] = '\0';
        snprintf(id, 80, "%d", iface->flowids[i]);
        strncat(flowids, id, bufsz);
        bufsz -= strlen(id);
        bufsz = (bufsz < 0) ? 0 : bufsz;
        strncat(flowids, ",", bufsz);
        bufsz--;
        bufsz = (bufsz < 0) ? 0 : bufsz;
    }
    assert(*(strchr(flowids, '\0') - 1) == ',');
    *(strchr(flowids, '\0') - 1) = '\0'; /* remove trailing comma */

    buf = malloc(1024);
    if(!buf) logea(__FILE__, __LINE__, NULL);
    buf[0] = '\0';
    snprintf(buf, 1024, "%s:%s:%.2f,%.2f,%.2f,%.2f:%s",
            addr, flowids, iface->rttmin, iface->rttavg,
            iface->rttmax, iface->rttvar,
            (iface->flags ? iface->flags : ""));

    return buf;

    out:
    loge(LOG_DEBUG, __FILE__, __LINE__);
    return NULL;
} /* }}} */

int iface_cmp_ip(const void *v1, const void *v2) /* {{{ */
{
    struct iface *i1 = (struct iface *)v1;
    struct iface *i2 = (struct iface *)v2;
    return (i1->ip > i2->ip) - (i1->ip < i2->ip);
} /* }}} */

int iface_cmp_ip_data(const void *v1, const void *v2, void *dummy) /* {{{ */
{
    return iface_cmp_ip(v1, v2);
} /* }}} */

int iface_cmp_ip_ttl_data(const void *v1, const void *v2, void *dummy) /* {{{ */
{
    struct iface *i1 = (struct iface *)v1;
    struct iface *i2 = (struct iface *)v2;
    return 2*((i1->ip > i2->ip) - (i1->ip < i2->ip)) +
            (i1->ttl > i2->ttl) - (i1->ttl < i2->ttl);
} /* }}} */

static int iface_cmp_ip_qsort(const void *v1, const void *v2) /* {{{ */
{
    struct iface *i1 = *(struct iface **)v1;
    struct iface *i2 = *(struct iface **)v2;
    return (i1->ip > i2->ip) - (i1->ip < i2->ip);
} /* }}} */

void iface_logd(unsigned verbosity, const struct iface *iface) /* {{{ */
{
    char *s = iface_tostr(iface);
    if(!s) return;
    logd(verbosity, "%s", s);
    free(s);
} /* }}} */

void iface_logl(unsigned verbosity, const struct iface *iface) /* {{{ */
{
    char *s = iface_tostr(iface);
    if(!s) return;
    logd(verbosity, "%s\n", s);
    free(s);
} /* }}} */

static struct iface * iface_create_str(const char *buf, /* {{{ */
        struct timespec tstamp, int ttl)
{
    // 150.164.11.94:0:33.62,42.64,49.93,6.86:
    struct iface *iface;
    char addr[80], flowids[1024], flags[1024];
    int r;

    iface = malloc(sizeof(struct iface));
    if(!iface) logea(__FILE__, __LINE__, NULL);

    iface->tstamp = tstamp; 
    iface->ttl = ttl;
    iface->flags = NULL;

    flags[0] = '\0';
    r = sscanf(buf, "%80[^:]:%1023[^:]:%f,%f,%f,%f:%1023s", addr,
            flowids, &iface->rttmin, &iface->rttavg,
            &iface->rttmax, &iface->rttvar, flags);
   
    if(r < 6) goto out_iface;
    if(!inet_pton(AF_INET, addr, &iface->ip)) goto out_iface;

    {
        int ids[256];
        char *id, *ptr;
        iface->nflowids = 0;
        ptr = flowids;
        for(id = strsep(&ptr, ","); id; id = strsep(&ptr, ",")) {
            ids[iface->nflowids] = atoi(id);
            iface->nflowids++;
        }
        iface->flowids = malloc(iface->nflowids * sizeof(int));
        if(!iface->flowids) logea(__FILE__, __LINE__, NULL);
        memcpy(iface->flowids, ids, iface->nflowids * sizeof(int));
    }
    if(strlen(flags) > 0) {
        iface->flags = strdup(flags);
        if(!iface->flags) logea(__FILE__, __LINE__, NULL);
    }

    return iface;

    out_iface:
    loge(LOG_FATAL, __FILE__, __LINE__);
    free(iface);
    return NULL;
} /* }}} */

int iface_ttl(const struct iface *iface) { return iface->ttl; }

int iface_random_flowid(const struct iface *iface) { /* {{{ */
    int i = drand48() * iface->nflowids;
    return iface->flowids[i];
} /* }}} */

/*****************************************************************************
 * pathdb implementations
 ****************************************************************************/
struct pathdb * pathdb_create(int max_aliases) /* {{{ */
{
    struct pathdb *db = malloc(sizeof(struct pathdb));
    if(!db) logea(__FILE__, __LINE__, NULL);
    db->max_aliases = max_aliases;
    db->dst2entry = map_create(map_cmp_uint32, NULL, NULL);
    if(!db->dst2entry) logea(__FILE__, __LINE__, "map_create failed");
    return db;
} /* }}} */

void pathdb_destroy(struct pathdb *db) { /* {{{ */
    map_destroy(db->dst2entry, pathdb_free_dst2entry);
    free(db);
} /* }}} */

void pathdb_alias(struct pathdb *db, struct path *p) /* {{{ */
{
    struct path *newp, *oldp;
    struct pathentry *e = pathdb_init_dst(db, p->dst);
    newp = path_create_copy(p);
    oldp = dlist_find_remove(e->dl, newp, pathdb_cmp_path, NULL);
    if(oldp) {
        dlist_push_right(e->dl, oldp);
        assert(e->dl->count <= db->max_aliases);
        path_destroy(newp);
        p->alias = oldp->alias;
    } else {
        dlist_push_right(e->dl, newp);
        while(e->dl->count > db->max_aliases) {
            path_destroy(dlist_pop_left(e->dl));
        }
        newp->alias = e->maxalias;
        e->maxalias++;
        p->alias = newp->alias;
    }
} /* }}} */

int pathdb_naliases(struct pathdb *db, uint32_t dst) /* {{{ */
{
    struct pathentry *e = pathdb_init_dst(db, dst);
    return e->maxalias;
} /* }}} */

int pathdb_cmp_path(void *p1, void *p2, void *dummy) /* {{{ */
{
    uint32_t flags = PATH_DIFF_FLAG_FIX_STARS |
                PATH_DIFF_FLAG_FILL_MISSING;
    struct path_changes *pc = path_diff(p1, p2, flags);
    int changes = pc->gross_changes;
    path_pc_destroy(pc);
    return changes;
} /* }}} */

void pathdb_free_dst2entry(void *dst, void *entry, void *dummy) /* {{{ */
{
    struct pathentry *e = (struct pathentry *)entry;
    assert(dst == &(e->dst));
    pathdb_entry_destroy(e);
} /* }}} */

struct pathentry * pathdb_init_dst(struct pathdb *db, uint32_t dst) /* {{{ */
{
    struct pathentry *e = map_find(db->dst2entry, &dst, NULL);
    if(!e) {
        e = pathdb_entry_create(dst);
        map_assert_insert(db->dst2entry, &(e->dst), e);
    }
    return e;
} /* }}} */

struct pathentry * pathdb_entry_create(uint32_t dst) /* {{{ */
{
    struct pathentry *e = malloc(sizeof(struct pathentry));
    if(!e) logea(__FILE__, __LINE__, NULL);
    e->dst = dst;
    e->maxalias = 0;
    e->dl = dlist_create();
    if(!e->dl) logea(__FILE__, __LINE__, "dlist_create failed");
    return e;
} /* }}} */

void pathdb_entry_destroy(struct pathentry *entry) /* {{{ */
{
    dlist_destroy(entry->dl, path_destroy_void);
    free(entry);
} /* }}} */

