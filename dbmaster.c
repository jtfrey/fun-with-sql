/*
 * dbmaster
 *
 * Creates and populates a database with random data on a periodic
 * interval.
 *
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#include <math.h>
#include <unistd.h>
#include <errno.h>

#include <sqlite3.h>

#ifdef HAVE_GETOPT_LONG_GETOPT_H
#   include <getopt.h>
#elif HAVE_GETOPT_LONG_UNISTD_H
#else
#   error No header containing getopt_long() present
#endif

#ifdef HAVE_STDBOOL_H
#   include <stdbool.h>
#else
#   define bool     int
#   define true     1
#   define false    0
#endif

#ifndef DEFAULT_DB_NAME
#   define DEFAULT_DB_NAME     :memory:
#endif

#define XSTR(a) STRINGIFY(a)
#define STRINGIFY(X)            #X
#define DEFAULT_DB_NAME_STR     XSTR(DEFAULT_DB_NAME)
static const char *default_db_name_str = DEFAULT_DB_NAME_STR;

#ifndef DEFAULT_PERIOD
#   define DEFAULT_PERIOD       5       /* in seconds */
#endif
#if DEFAULT_PERIOD < 1
#   error Invalid DEFAULT_PERIOD < 1
#endif

#ifndef DEFAULT_RNG_SEED
#   define DEFAULT_RNG_SEED     ((unsigned int)0xb00face)
#endif

#ifndef DEFAULT_RANGE_LO
#   define DEFAULT_RANGE_LO     0
#endif

#ifndef DEFAULT_RANGE_HI
#   define DEFAULT_RANGE_HI     RAND_MAX
#endif

/**/

static const char *rngTableCreate =
                        "CREATE TABLE rng (\n"
                        "    seed       INTEGER,\n"
                        "    int_value  INTEGER,\n"
                        "    frac_value DOUBLE,\n"
                        "    timestamp  INTEGER\n"
                        ");\n"
                        "CREATE UNIQUE INDEX rng_rows ON rng(seed, int_value, frac_value, timestamp);\n";

/**/

static struct option dbmaster_opts[] = {
        { "help",       no_argument,            NULL,   'h' },
        { "dbfile",     required_argument,      NULL,   'f' },
        { "seed",       required_argument,      NULL,   's' },
        { "lo",         required_argument,      NULL,   'L' },
        { "hi",         required_argument,      NULL,   'H' },
        { "iter",       required_argument,      NULL,   'i' },
        { "period",     required_argument,      NULL,   'p' },
        { NULL,         0,                      NULL,   0 }
     };
static const char *dbmaster_opts_str = "hf:s:L:H:i:p:";

/**/

void
usage(
    const char  *exe
)
{
    printf(
"usage:\n\n"
"    %s {options}\n\n"
"  options:\n\n"
"    -h/--help                  show this help text\n"
"    -f/--dbfile <file-path>    create/update the SQLite database at this path\n"
"                               (default: %s)\n"
"    -s/--seed #                RNG seed value as an unsigned 32-bit value\n"
"                               (default: %u)\n"
"    -L/--low #                 low value for random number generator\n"
"                               (default: %d)\n"
"    -H/--high #                high value for random number generator\n"
"                               (default: %d)\n"
"    -i/--iter #                maximum number of iterations; any integer less\n"
"                               than or equal to zero implies no limit (which is\n"
"                               the default)\n"
"    -p/--period #              seconds to wait between record additions\n"
"                               (default: %d)\n"
"\n",
        exe,
        default_db_name_str,
        DEFAULT_RNG_SEED,
        DEFAULT_RANGE_LO,
        DEFAULT_RANGE_HI,
        DEFAULT_PERIOD);
}

/**/

double
genrandom(
    unsigned int    *seed
)
{
    int             r = rand_r(seed);
    
    return (double)r / (double)RAND_MAX;
}

/**/

int
main(
    int             argc,
    char* const     argv[]
)
{
    const char      *fname = default_db_name_str;
    unsigned int    seed = DEFAULT_RNG_SEED;
    int             period = DEFAULT_PERIOD;
    int             lo = DEFAULT_RANGE_LO;
    int             hi = DEFAULT_RANGE_HI;
    int             iter = -1;
    
    int             ch, rc, flags;
    const char      *iter_log_fmt;
    sqlite3         *dbconn = NULL;
    sqlite3_stmt    *insert_stmt = NULL;
    const char      *tmp_s;
    
    while ((ch = getopt_long(argc, argv, dbmaster_opts_str, dbmaster_opts, NULL)) != -1) {
        switch ( ch ) {
            case 'h':
                usage(argv[0]);
                return 0;
            case 'f':
                fname = optarg;
                break;
            case 's': {
                char            *endp = NULL;
                unsigned long   new_seed = strtoul(optarg, &endp, 0);
                
                if ( endp > optarg ) {
                    if ( new_seed <= 0xffffffff ) {
                        seed = new_seed;
                    } else {
                        fprintf(stderr, "ERROR:  invalid seed -- must be 0 ≤ %lu < %lu\n", new_seed, 0xffffffffL);
                        return EINVAL;
                    }
                } else {
                    fprintf(stderr, "ERROR:  unable to parse seed: %s\n", optarg);
                    return EINVAL;
                }
                break;
            }
            case 'L': {
                char    *endp = NULL;
                long    new_endpoint = strtol(optarg, &endp, 0);
                
                if ( endp > optarg ) {
                    if ( new_endpoint >= 0 ) {
                        if ( new_endpoint >= hi ) {
                            fprintf(stderr, "ERROR:  low value %ld >= high value %d (?)\n", new_endpoint, hi);
                            exit(EINVAL);
                        }
                        lo = new_endpoint;
                    } else {
                        fprintf(stderr, "ERROR:  invalid low value -- %ld is not >= 0\n", new_endpoint);
                        return EINVAL;
                    }
                } else {
                    fprintf(stderr, "ERROR:  unable to parse low value: %s\n", optarg);
                    return EINVAL;
                }
                break;
            }
            case 'H': {
                char    *endp = NULL;
                long    new_endpoint = strtol(optarg, &endp, 0);
                
                if ( endp > optarg ) {
                    if ( new_endpoint >= 0 ) {
                        if ( new_endpoint <= lo ) {
                            fprintf(stderr, "ERROR:  high value %ld <= low value %d (?)\n", new_endpoint, lo);
                            exit(EINVAL);
                        }
                        hi = new_endpoint;
                    } else {
                        fprintf(stderr, "ERROR:  invalid high value -- %ld is not >= 0\n", new_endpoint);
                        return EINVAL;
                    }
                } else {
                    fprintf(stderr, "ERROR:  unable to parse high value: %s\n", optarg);
                    return EINVAL;
                }
                break;
            }
            case 'i': {
                char    *endp = NULL;
                long    new_iter = strtol(optarg, &endp, 0);
                
                if ( endp > optarg ) {
                    if ( new_iter > 0 ) {
                        if ( new_iter > INT_MAX ) {
                            fprintf(stderr, "ERROR:  iteration count %ld exceeds INT_MAX\n", new_iter);
                            exit(EINVAL);
                        }
                        iter = new_iter;
                    } else {
                        iter = -1;
                    }
                } else {
                    fprintf(stderr, "ERROR:  unable to parse iteration count: %s\n", optarg);
                    return EINVAL;
                }
                break;
            }
            case 'p': {
                char    *endp = NULL;
                long    new_period = strtol(optarg, &endp, 0);
                
                if ( endp > optarg ) {
                    if ( new_period > 0 ) {
                        period = new_period;
                    } else {
                        fprintf(stderr, "ERROR:  invalid period -- %ld is not > 0\n", new_period);
                        return EINVAL;
                    }
                } else {
                    fprintf(stderr, "ERROR:  unable to parse period: %s\n", optarg);
                    return EINVAL;
                }
                break;
            }
        }
    }
    
    if ( iter > 0 ) {
        iter_log_fmt = "- [%3$8d] Random number: %1$lf => %2$d\n";
    } else {
        iter_log_fmt = "- Random number: %1$lf => %2$d\n";
    }
    
    printf("- Initial random number: %lf\n", genrandom(&seed));
    
    /*
     * Get the SQLite database opened
     */
#ifdef HAVE_SQLITE3_OPEN_V2
    flags = ((strcmp(fname, ":memory:") == 0) ? SQLITE_OPEN_MEMORY : (SQLITE_OPEN_URI )) | SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
    rc = sqlite3_open_v2(fname, &dbconn, flags, NULL);
#else
    rc = sqlite3_open(fname, &dbconn);
#endif
    if ( rc != SQLITE_OK ) {
        fprintf(stderr, "ERROR:  failed while opening database connection: %s\n", sqlite3_errstr(rc));
        exit(rc);
    }
    
    /*
     * Try to prepare a query for inserting data into our table:
     */
    flags = 0;
try_sql_prepare:
    rc = sqlite3_prepare_v2(dbconn, "INSERT INTO rng (seed, int_value, frac_value, timestamp) VALUES (?, ?, ?, CAST(strftime('%s', 'now') AS INT))", -1, &insert_stmt, NULL);
    tmp_s = "preparing INSERT query";
    if ( rc != SQLITE_OK) {
        if ( (flags == 0) && (rc == SQLITE_ERROR) ) {
            /*
             * Assume that the table didn't exist and try to create it:
             */
            rc = sqlite3_exec(dbconn, rngTableCreate, NULL, NULL, NULL);
            if ( rc == SQLITE_OK ) {
                flags++;
                goto try_sql_prepare;
            }
            tmp_s = "creating rng table";
        }
        if ( rc != SQLITE_OK ) {
            fprintf(stderr, "ERROR:  failed while %s (%d.%d): %s\n", tmp_s, rc, sqlite3_extended_errcode(dbconn), sqlite3_errmsg(dbconn));
            sqlite3_close_v2(dbconn);
            exit(rc);
        }
    }
    
    while ( iter != 0 ) {
        double      r = genrandom(&seed);
        double      di = (double)hi - (double)lo;
        int         i = (float)(r * di) + lo;
        
        /* Print to the screen: */
        printf(iter_log_fmt, r, i, iter);
        
        /* Log to the database: */
        rc = sqlite3_reset(insert_stmt);
        if ( rc == SQLITE_OK ) {
            rc = sqlite3_bind_int(insert_stmt, 1, *((int*)&seed));
            if ( rc == SQLITE_OK ) {
                rc = sqlite3_bind_int(insert_stmt, 2, i);
                if ( rc == SQLITE_OK ) {
                    rc = sqlite3_bind_double(insert_stmt, 3, r);
                    if ( rc == SQLITE_OK ) {
                        rc = sqlite3_step(insert_stmt);
                        if ( rc == SQLITE_DONE ) rc = SQLITE_OK;
                    }
                }
            }
        }
        /* Handle all errors right here: */
        if ( rc != SQLITE_OK ) {
            fprintf(stderr, "ERROR:  failed logging random number to database (%d.%d): %s\n", rc, sqlite3_extended_errcode(dbconn), sqlite3_errmsg(dbconn));
        }
        
        if ( iter > 0 ) --iter;
        if ( iter != 0 ) sleep(period);
    }
    return 0;
}
