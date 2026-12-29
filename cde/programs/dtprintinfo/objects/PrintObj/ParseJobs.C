/*
 * CDE - Common Desktop Environment
 *
 * Copyright (c) 1993-2012, The Open Group. All rights reserved.
 *
 * These libraries and programs are free software; you can
 * redistribute them and/or modify them under the terms of the GNU
 * Lesser General Public License as published by the Free Software
 * Foundation; either version 2 of the License, or (at your option)
 * any later version.
 *
 * These libraries and programs are distributed in the hope that
 * they will be useful, but WITHOUT ANY WARRANTY; without even the
 * implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 * PURPOSE. See the GNU Lesser General Public License for more
 * details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with these libraries and programs; if not, write
 * to the Free Software Foundation, Inc., 51 Franklin Street, Fifth
 * Floor, Boston, MA 02110-1301 USA
 */
/* $TOG: ParseJobs.C /main/12 1998/08/03 16:30:29 mgreess $ */
/*                                                                      *
 * (c) Copyright 1993, 1994 Hewlett-Packard Company                     *
 * (c) Copyright 1993, 1994 International Business Machines Corp.       *
 * (c) Copyright 1993, 1994 Sun Microsystems, Inc.                      *
 * (c) Copyright 1993, 1994 Novell, Inc.                                *
 */

#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#if defined(_AIX)
   /*
    * XXXXX - AIX hack alert!!! This is needed for an AIX defect
    * in the definition of inet_addr in <arpa/inet.h>
    */
extern "C" in_addr_t inet_addr(const char *);
#endif
#include <arpa/inet.h>
#include <netdb.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <string.h>
#include <dirent.h>
#include <time.h>
#include <stdlib.h>
#include <ctype.h>
#include <X11/Intrinsic.h>

#include <string>

#include "dtprintinfomsg.h"

#ifdef NO_REGCOMP
  #include <ctype.h>
  #if defined(SVR4) || defined(SYSV)
    #include <libgen.h>
  #endif
#else
  #include <regex.h>
#endif

#if defined(aix)
extern "C" { int rresvport(int *); }
#endif

#if defined(aix)
  extern "C" { extern int seteuid(uid_t); }
#endif
#define SETEUID(id) seteuid((uid_t)id)

#include "ParseJobs.h"
#include "Invoke.h"

char *ShellQuote(const char *s);	// Queue.C

static int G_AIX_LOCAL = 0;

// The job list every parser hands back to Queue::ParseOutput: one
// "printer|name|number|owner|date|time|size\n" record per job.  The
// buffer is kept between calls (the caller never frees it).
typedef struct
{
   char *data;
   size_t len;
   size_t cap;
} JobBuf;

static void JobBufReset(JobBuf *b)
{
   if (!b->data)
    {
      b->cap = BUFSIZ;
      b->data = (char *)malloc(b->cap);
      if (!b->data)
	 b->cap = 0;
    }
   b->len = 0;
   if (b->data)
      b->data[0] = '\0';
}

// Append one record.  The fields come from print-system output (some of
// it from remote servers), so a missing or empty field becomes "-" and
// the separators '|' and newlines are replaced, or Queue::ParseOutput
// would read the wrong columns.  Returns 1 if the record was added.
static int JobBufAdd(JobBuf *b, const char *field[7])
{
   size_t need = 8, n;
   int i;
   char *d;
   const char *f;

   if (!b->data)
      return 0;
   for (i = 0; i < 7; i++)
      need += (field[i] && *field[i]) ? strlen(field[i]) : 1;
   if (b->len + need > b->cap)
    {
      size_t ncap = b->cap * 2;
      char *nd;
      if (ncap < b->len + need)
	 ncap = b->len + need;
      if (!(nd = (char *)realloc(b->data, ncap)))
	 return 0;
      b->data = nd;
      b->cap = ncap;
    }
   d = b->data + b->len;
   for (i = 0; i < 7; i++)
    {
      f = (field[i] && *field[i]) ? field[i] : "-";
      for (n = 0; f[n]; n++)
	 *d++ = (f[n] == '|' || f[n] == '\n' || f[n] == '\r') ? ' ' : f[n];
      *d++ = (i < 6) ? '|' : '\n';
    }
   *d = '\0';
   b->len = d - b->data;
   return 1;
}

static char *JobBufData(JobBuf *b)
{
   static char empty[1];

   empty[0] = '\0';
   return b->data ? b->data : empty;
}

// Split a line into blank-separated words in place.  Returns the count.
static int SplitWords(char *line, char **word, int max)
{
   int n = 0;
   char *s = line;

   while (*s && n < max)
    {
      while (*s == ' ' || *s == '\t')
	 s++;
      if (!*s)
	 break;
      word[n++] = s;
      while (*s && *s != ' ' && *s != '\t')
	 s++;
      if (*s)
	 *s++ = '\0';
    }
   return n;
}

// Return the next line of *rest (NUL-terminated, CR removed) and move
// *rest past it, or NULL at the end of the text.
static char *NextLine(char **rest)
{
   char *line = *rest, *c;

   if (!line || !*line)
    {
      *rest = NULL;
      return NULL;
    }
   if ((c = strchr(line, '\n')))
    {
      *c++ = '\0';
      *rest = c;
    }
   else
      *rest = NULL;
   if ((c = strchr(line, '\r')))
      *c = '\0';
   return line;
}

// Join words first..last (from SplitWords on one line) back into one
// string with blanks between them.
static char *JoinWords(char **word, int first, int last)
{
   char *c;

   for (c = word[first]; c < word[last]; c++)
      if (*c == '\0')
	 *c = ' ';
   return word[first];
}

#define MAX_WORDS 64

int RemotePrintJobs(char *server, char *printer, char **job_list, int *n_jobs)
{
   *n_jobs = 0;
   *job_list = NULL;

   // hookup to Server
   int sockfd;
   if ((sockfd = ConnectToPrintServer(server, 15)) == -1)
      return 0;

   char *output = NULL;
   int rc = 0;
   if (SendPrintJobStatusReguest(sockfd, printer))
    {
      // Read the whole reply, growing the buffer as needed, with room for
      // the terminating NUL and a limit against a server that never stops.
      size_t cap = 512, used = 0;
      ssize_t n;
      output = (char *)malloc(cap + 1);
      while (output)
       {
	 if (used == cap)
	  {
	    char *bigger;
	    if (cap >= 1024 * 1024 ||
		!(bigger = (char *)realloc(output, cap * 2 + 1)))
	       break;
	    output = bigger;
	    cap *= 2;
	  }
	 if ((n = read(sockfd, output + used, cap - used)) <= 0)
	    break;
	 used += n;
       }
      if (output)
	 output[used] = 0;
      close(sockfd);
      rc = 1;
    }
   if (output)
    {
      if (*output)
         rc = ParseRemotePrintJobs(printer, output, job_list, n_jobs);
      free(output);
    }
   return rc;
}

int ParseRemotePrintJobs(char *printer, char *jobs, char **job_list,
			 int *n_jobs)
{
   *n_jobs = 0;
   *job_list = NULL;

   int rc = 0;
   if (jobs && *jobs)
    {
      switch (DetermineOutput(jobs))
      {
      case AIX_V2_OUTPUT:
         rc = ParseAIXv2PrintJobs(printer, jobs, job_list, n_jobs);
         break;
      case AIX_V3_OUTPUT:
         rc = ParseAIXv3PrintJobs(printer, jobs, job_list, n_jobs);
         break;
      case BSD_OUTPUT:
         rc = ParseBSDPrintJobs(printer, jobs, job_list, n_jobs);
         break;
      default:
      case UNKNOWN_OUTPUT:
	 rc = 1;
         break;
      }
    }
   return rc;
}

static void connect_timeout(int not_used)
{
   not_used = 0;
}

// Create a connection to the remote printer server.
int ConnectToPrintServer(const char *rhost, int timeout)
{
   struct hostent *hp;
   struct servent *sp;
   struct sockaddr_in sin;
   int s = -1, lport = IPPORT_RESERVED - 1;

   // Get the host address and port number to connect to.
   if (!(hp = gethostbyname(rhost)))
    {
      unsigned long tmpaddr = inet_addr(rhost);
      hp = gethostbyaddr((char *)&tmpaddr, sizeof(tmpaddr), AF_INET);
    }
   if (hp == NULL)
      return -1;
   if (!(sp = getservbyname("printer", "tcp")))
      return -1;

   memset((char *)&sin, 0, sizeof(sin));
   memcpy((char *)&sin.sin_addr, hp->h_addr, hp->h_length);
   sin.sin_family = hp->h_addrtype;
   sin.sin_port = sp->s_port;

   // run as user's UID, but with privileges from root
   SETEUID(0);

   // Try connecting to the server from a privileged port.
   /* FIXME: Test for the presence of rresvport and provide a substitute
    *        if necessary. Linux C library support:
    * dietlibc: no rresvport, defines __dietlibc__
    * musl: no rresvport
    * uclibc: rresvport, defines __GLIBC__
    */
#if !defined(__linux__) || defined(__GLIBC__)
   s = rresvport(&lport);
#endif
   if (s < 0)
    {
      SETEUID(getuid());
      return -1;
    }

   signal(SIGALRM, connect_timeout);
   if (timeout > 0)
      alarm(timeout);
   else
      alarm(15);
   if (connect(s, (struct sockaddr *)&sin, sizeof(sin)) < 0) 
    {
      close(s);
      s = -1;
    }
   alarm(0);
   SETEUID(getuid());
   return s;
}

int SendPrintJobStatusReguest(int sockfd, const char *printer)
{
   char buf[300];
   int size;

   // lpd "send queue state (long)" request: \4queue SP LF
   size = snprintf(buf, sizeof(buf), "%c%s \n", '\4', printer);
   if (size < 0 || size >= (int)sizeof(buf) ||
       write(sockfd, buf, size) != size)
    {
      close(sockfd);
      return 0;
    }
   return 1;
}

JobOutputType DetermineOutput(char *output)
{
   char *s;
   int i;
   static int first_time = 1;
#ifdef NO_REGCOMP
   static char *aixv2_pattern;
   static char *aixv3_pattern;
   static char *bsd_pattern;
   /* 
    * Due to bug in regcmp/regex (bug id 1191772), change to C locale for
    * this parsing work.  And change back at end of procedure.  This workaround
    * appears to be ok since the print service output parsed here is in a
    * "C locale" 8-bit form for inter-machine networking.
    */
   setlocale(LC_ALL, "C"); 

   if (first_time)
    {
      aixv2_pattern = regcmp("dev.*arg.*status.*request", (char *)NULL);
      aixv3_pattern = regcmp("Queue.*Dev.*Status.*Job", (char *)NULL);
      bsd_pattern = regcmp(":.*\\[.*\\]", (char *)NULL);
      first_time = 0;
    }
#else
   static regex_t aixv2_pattern;
   static regex_t aixv3_pattern;
   static regex_t bsd_pattern;

   if (first_time)
    {
      regcomp(&aixv2_pattern, "dev.*arg.*status.*request", REG_NOSUB);
      regcomp(&aixv3_pattern, "Queue.*Dev.*Status.*Job", REG_NOSUB);
      regcomp(&bsd_pattern, ":.*\\[.*\\]", REG_NOSUB);
      first_time = 0;
    }
#endif

   s = output;
   i = 0;
   while (i < 10 && s && *s)
    {
#ifdef NO_REGCOMP
      if (regex(bsd_pattern, s)) {
   	 setlocale(LC_ALL, ""); 
	 return BSD_OUTPUT;
      }
      if (regex(aixv3_pattern, s)) {
   	 setlocale(LC_ALL, ""); 
	 return AIX_V3_OUTPUT;
      }
      if (regex(aixv2_pattern, s)) {
   	 setlocale(LC_ALL, ""); 
	 return AIX_V2_OUTPUT;
      }
#else
      if (!regexec(&bsd_pattern, s, (size_t)0, NULL, 0))
	 return BSD_OUTPUT;
      if (!regexec(&aixv3_pattern, s, (size_t)0, NULL, 0))
	 return AIX_V3_OUTPUT;
      if (!regexec(&aixv2_pattern, s, (size_t)0, NULL, 0))
	 return AIX_V2_OUTPUT;
#endif
      if ((s = strchr(s, '\n')))
         s++;
      i++;
    }
#ifdef NO_REGCOMP
   setlocale(LC_ALL, "");
#endif
   return UNKNOWN_OUTPUT;
}

/////////////////////////////   LOCAL PARSERS /////////////////////////////////

#ifdef aix
void LocalPrintJobs(char *printer, char **job_list, int *n_jobs)
{
   char *output = NULL;
   // The name is quoted and can be any length: size the buffer for it.
   char *qp = ShellQuote(printer);
   char *cmd = new char[strlen(qp) + 20];

   sprintf(cmd, "LANG=C enq -LP%s", qp);
   delete [] qp;
   Invoke *_thread = new Invoke(cmd, &output);

   // run as user's UID, but with privileges from root
   SETEUID(0);
   G_AIX_LOCAL = 1;
   ParseAIXv3PrintJobs(printer, output, job_list, n_jobs);
   G_AIX_LOCAL = 0;
   SETEUID(getuid());

   delete [] cmd;
   free(output);	// malloc'd by Invoke
   delete _thread;
}
#endif

#if defined(sun)

// JET - this *really* needs to be re-written for sun

// I tried to mitigate some of the more stupider code segments in
// check_dir() for example, but...  It's a C++ file, yet someone who
// does not appear to know C++ very well wrote this crap in... C, sort
// of.

#warning "This SUN local parser code is unsafe, please re-write"

// SUN LOCAL PARSER, actually this gets the local information from the file
// system, it should have the good performance since no processes (lpstat)
// are needed.

typedef struct
{
   int immediate;
   long secs;
   char *line;
} StatusLineStruct, *StatusLine, **StatusLineList;

#define TMP_DIR "/var/spool/lp/tmp"
#define REQ_DIR "/var/spool/lp/requests/%s/"
#define SPOOL_DIR "/var/spool/lp/tmp/%s/"

static void check_dir(char *printer, char *tmp_dir, StatusLineList *job_list,
                      int *n_jobs, int prev_n_jobs);
static int SortJobs(const void *, const void *);

void LocalPrintJobs(char *printer, char **return_job_list, int *return_n_jobs)
{
   DIR *lp_tmp_dir;
   struct dirent *dir_struct;
   struct stat statbuff;
   int n_jobs = 0;
   int i;
   char oldpwd[300];
   int current_size;
   int len;

   static char *job_list1 = NULL;
   static int prev_buf_size = 0;
   static StatusLineList job_list = NULL;
   static int prev_n_jobs = 0;

   if (prev_buf_size == 0)
    {
      prev_buf_size = BUFSIZ;
      job_list1 = (char *)malloc(prev_buf_size);
    }

   current_size = 0;
   *job_list1 = '\0';
   *return_n_jobs = 0;
	
   // run as user's UID, but with privileges from root
   SETEUID(0);

   getcwd(oldpwd, 300);
   if (getenv("TMP_DIR"))
      chdir(getenv("TMP_DIR"));
   else
      chdir(TMP_DIR);
   if (!(lp_tmp_dir = opendir(".")))
    {
      *return_job_list = NULL;
      *return_n_jobs = 0;
      chdir(oldpwd);
      SETEUID(getuid());
      return;
    }

   dir_struct = readdir(lp_tmp_dir);
   for ( ; dir_struct ; dir_struct = readdir(lp_tmp_dir))
    {
      if (*dir_struct->d_name == '.')
         continue;
      if (stat(dir_struct->d_name, &statbuff) >= 0 &&
          statbuff.st_mode & S_IFDIR)
       {
         chdir(dir_struct->d_name);
         check_dir(printer, dir_struct->d_name, &job_list, &n_jobs,
		   prev_n_jobs);
         chdir("..");
       }
    }
   closedir(lp_tmp_dir);
   prev_n_jobs = prev_n_jobs > n_jobs ? prev_n_jobs : n_jobs;
   qsort(job_list, n_jobs, sizeof(StatusLineList), SortJobs);
   for (i = 0; i < n_jobs; i++)
    {
      len = strlen(job_list[i]->line);
      if (prev_buf_size < (current_size + len + 1))
         job_list1 = (char *) realloc(job_list1, (current_size + len + 1) *
				      sizeof(char *));
      memcpy(job_list1 + current_size, job_list[i]->line, len);
      current_size += len;
    }
   *(job_list1 + current_size) = '\0';
   prev_buf_size = prev_buf_size > current_size ? prev_buf_size : current_size;
   *return_job_list = job_list1;
   *return_n_jobs = n_jobs;
   chdir(oldpwd);
   SETEUID(getuid());
}

// JET - this whole function is atrocious and should be re-written in C++
static void check_dir(char *printer, char *tmp_dir, StatusLineList *job_list,
                      int *n_jobs, int prev_n_jobs)
{
   DIR *lp_tmp_dir;
   struct dirent *dir_struct;
   char buf[256];
   int spool_len;
   int line_ct;
   char *line;
   char date_str[100];
   char owner[100];
   char job_size[100];
   FILE *req, *job;
   time_t secs;
   int found;
   int immediate;
   char *s;
   char title[200];
   char *jobname;
   StatusLineList j_list;

   char *filename = new char[PATH_MAX];
   char *filename1 = new char[PATH_MAX];
   char *request = new char[PATH_MAX];
   char *spool_dir = new char[PATH_MAX];

   if (getenv("REQ_DIR"))
       snprintf(request, sizeof(request), "%s/%s", getenv("REQ_DIR"), tmp_dir);
   else
       snprintf(request, sizeof(request), REQ_DIR, tmp_dir);
   snprintf(spool_dir, sizeof(spool_dir), "%s/%s", SPOOL_DIR, tmp_dir);
   spool_len = strlen(spool_dir);

   if (!(lp_tmp_dir = opendir(".")))
    {
      delete [] filename;
      delete [] filename1;
      delete [] request;
      delete [] spool_dir;
      return;
    }

   dir_struct = readdir(lp_tmp_dir);
   for ( ; dir_struct ; dir_struct = readdir(lp_tmp_dir))
    {
      int len = strlen(dir_struct->d_name);
      if (len < 3)
	 continue;
      if (strcmp(dir_struct->d_name + len - 2, "-0"))
	 continue;

      std::string file_req(request);
      file_req.append(dir_struct->d_name);

      if (!(req = fopen(file_req.c_str(), "r")))
	 continue;
      if (!(job = fopen(dir_struct->d_name, "r")))
       {
         fclose(req);
	 continue;
       }
      found = 1;
      immediate = 0;
      title[0] = '\0';
      filename[0] = '\0';
      filename1[0] = '\0';
      date_str[0] = '\0';
      owner[0] = '\0';
      job_size[0] = '\0';
      while (found && fgets(buf, 100, job))
       {
	 line = strtok(buf, "\n");
	 switch (*line)
	 {
	 case 'H':
	    if (!strcmp("immediate", line + 2))
	       immediate = 1;
	    break;
	 case 'D':
	    if (strcmp(printer, line + 2))
	       found = 0;
	    break;
	 case 'F':
         {
//            *(spool_dir + spool_len) = '\0';
//            strncat(spool_dir, dir_struct->d_name, len - 1);
//            strcat(spool_dir, "1");
            std::string spool_chk(spool_dir);
            spool_chk.append(dir_struct->d_name);
            spool_chk.append("1");
            if (strcmp(spool_chk.c_str(), line + 2))
                snprintf(filename1, sizeof(filename1), "%s", line + 2);
            else
	       *filename1 = '\0';
         }
         break;
         case 'O':
            if (s = strrchr(line, ':'))
               *s = '\0';
            if (s = strrchr(line, '\''))
             {
               s++;
               for ( ; *s == ' '; s++)
                  ;
             }
            strcpy(filename, s);
	    if (*s == '\0')
	     {
	       if (s = strstr(line, "-T"))
		{
		  int i = 0;
		  s += 2;
		  while (1)
		   {
		     if (*s == ' ')
		      {
			if (i == 0)
			 {
                           i++;
			   break;
			 }
			else 
			 {
			   i--;
			   if (filename[i] != '\\')
			    {
			      i++;
			      break;
			    }
			 }
		      }
                     filename[i++] = *s;
		     s++;
		   }
                 filename[i] = '\0';
		}
	     }
	    break;
         case 'T':
	    if (s = strstr(line, "\\n"))
	       *s = '\0';
	    strcpy(title, line + 2);
	    break;
	 }
       }
      if (found)
       {
         line_ct = 1;
         while (line_ct)
          {
	    fgets(buf, 100, req);
	    line = strtok(buf, "\n");
	    switch (line_ct)
	    {
	    case 3:
	       if (s = strchr(line, '!'))
                {
		  *s = '\0';
		  s++;
                  strcpy(owner, s); 
                  strcat(owner, "@"); 
                  strcat(owner, line); 
		  if (s = strchr(owner, '.'))
		     *s = '\0';
                }
               else
                  strcpy(owner, line); 
	       break;
	    case 5: strcpy(job_size, line); break;
	    case 6: 
               secs = (time_t)atoi(line);
	       strftime(date_str, 100, "%b %e|%T", localtime(&secs));
	       line_ct = -1;
	       break;
	    }
	    line_ct++;
          }
         if (s = strstr(dir_struct->d_name, "-0"))
            *s = '\0';
         if (*filename)
            jobname = filename;
         else if (*filename1)
            jobname = filename1;
         else if (*title)
            jobname = title;
         else
          {
            sprintf(filename, "%s-%s", printer, dir_struct->d_name);
            jobname = filename;
          }
	 if (*n_jobs >= prev_n_jobs)
	  {
            if (*n_jobs == 0)
               *job_list = (StatusLineList) malloc(sizeof(StatusLine));
	    else
               *job_list = (StatusLineList) realloc(*job_list, (*n_jobs + 1) *
						    sizeof(StatusLine));
            j_list = *job_list;
	    j_list[*n_jobs] = (StatusLine) malloc(sizeof(StatusLineStruct));
	    len = 7 + strlen(printer) + strlen(jobname) + strlen(date_str) +
		  strlen(dir_struct->d_name) + strlen(owner) + strlen(job_size);
	    j_list[*n_jobs]->line = (char *) malloc(len);
	  }
	 else
	  {
	    j_list = *job_list;
	    len = 7 + strlen(printer) + strlen(jobname) + strlen(date_str) +
		  strlen(dir_struct->d_name) + strlen(owner) + strlen(job_size);
	    j_list[*n_jobs]->line = (char *)realloc(j_list[*n_jobs]->line, len);
	  }
         sprintf(j_list[*n_jobs]->line, "%s|%s|%s|%s|%s|%s\n", printer,
		 jobname, dir_struct->d_name, owner, date_str, job_size);
	 j_list[*n_jobs]->secs = (long) secs;
	 j_list[*n_jobs]->immediate = immediate;
	 (*n_jobs)++;
       }
      fclose(req);
      fclose(job);
    }
   closedir(lp_tmp_dir);
   delete [] filename;
   delete [] filename1;
   delete [] request;
   delete [] spool_dir;
}

static int SortJobs(const void *_first, const void *_second)
{
   StatusLineList first = (StatusLineList)_first;
   StatusLineList second = (StatusLineList)_second;

   if ((**first).immediate && !(**second).immediate)
      return -1;
   if (!(**first).immediate && (**second).immediate)
      return 1;
   if ((**first).immediate)
      return (int)((**second).secs - (**first).secs);
   else
      return (int)((**first).secs - (**second).secs);
}

#endif // SUN LOCAL PARSER

#if defined(__linux__) || defined(CSRG_BASED)

//Linux local parser
//
// Parses "lpq -Pprinter" output.  CUPS prints
//
//   Boomaga is ready and printing
//   Rank    Owner   Job     File(s)                         Total Size
//   active  diego   12      report.pdf                      104448 bytes
//
// or "Boomaga is ready" and "no entries"; LPRng and BSD lpd print a
// similar legend ("Rank [Pri] Owner Job Files Total Size") and job
// lines.  The output can be empty (lpq missing, CUPS not running) or
// anything else, so nothing here may assume a line exists.

void LocalPrintJobs(char *printer, char **return_job_list, int *return_n_jobs)
{
   static JobBuf jobs = { NULL, 0, 0 };
   char cmd[1000];
   char hostname[256];
   char day[16], month[16], date[16], stime[16], year[16];
   char datestr[40];
   char owner_at_host[512];
   char *word[MAX_WORDS];
   char *output = NULL;
   char *line, *next, *c;
   char *qname = printer;
   const char *field[7];
   const char *na = MESSAGE(NotAvailableL);
   int have_date = 0;
   int in_jobs = 0;
   int has_pri = 0;
   int n, base;

   JobBufReset(&jobs);
   *return_job_list = JobBufData(&jobs);
   *return_n_jobs = 0;
   if (!printer || !*printer)
      return;

   // The name can come from the network (lpstat -e), so quote it.
   char *qp = ShellQuote(printer);
#if defined(__FreeBSD__)
   snprintf(cmd, sizeof(cmd), "LANG=C /usr/local/bin/lpq -P%s", qp);
#else
   snprintf(cmd, sizeof(cmd), "LANG=C lpq -P%s", qp);
#endif
   delete [] qp;

   Invoke *_thread = new Invoke(cmd, &output);
   delete _thread;

   for (line = output; line && *line; line = next)
    {
      if ((next = strchr(line, '\n')))
	 *next++ = '\0';
      if ((c = strchr(line, '\r')))
	 *c = '\0';

      if (!in_jobs)
       {
	 // "Requests on ansel:" names the queue.
	 if (!strncmp(line, "Requests on ", 12))
	  {
	    n = SplitWords(line + 12, word, 1);
	    if (n == 1)
	     {
	       if ((c = strchr(word[0], ':')))
		  *c = '\0';
	       if (*word[0])
		  qname = word[0];
	     }
	    continue;
	  }

	 // Old-style host/date line: "host: Fri Oct  4 09:08:48 1996"
	 if (!have_date &&
	     sscanf(line, "%255[^:]: %15s %15s %15s %15s %15s", hostname, day,
		    month, date, stime, year) == 6 &&
	     isdigit((unsigned char)year[0]))
	  {
	    have_date = 1;
	    continue;
	  }

	 if (!strncmp(line, "no entries", 10))
	    break;

	 // The legend line starts the job lines.
	 n = SplitWords(line, word, 2);
	 if (n >= 1 && !strcmp(word[0], "Rank"))
	  {
	    has_pri = (n == 2 && !strcmp(word[1], "Pri"));
	    in_jobs = 1;
	  }
	 // Anything else is a status line ("Boomaga is ready ...").
	 continue;
       }

      //   "active mgreess    65  (standard input)       13482 bytes"
      //   "1st 0  mgreess    7   ParseJobs.C            33367 bytes"
      n = SplitWords(line, word, MAX_WORDS);
      base = has_pri ? 2 : 1;
      if (n < base + 4)
	 continue;

      field[0] = qname;
      if (n >= base + 5 && !strcmp(word[n - 1], "bytes"))
       {
	 // The file name may contain blanks: join the words between the
	 // job number and the size back together.
	 JoinWords(word, base + 2, n - 3);
	 field[6] = word[n - 2];
       }
      else
	 field[6] = word[base + 3];
      field[1] = word[base + 2];
      field[2] = word[base + 1];
      if (have_date && strcmp(qname, hostname))
       {
	 snprintf(owner_at_host, sizeof(owner_at_host), "%s@%s",
		  word[base], hostname);
	 field[3] = owner_at_host;
       }
      else
	 field[3] = word[base];
      if (have_date)
       {
	 snprintf(datestr, sizeof(datestr), "%s %s", month, date);
	 field[4] = datestr;
	 field[5] = stime;
       }
      else
       {
	 field[4] = na;
	 field[5] = na;
       }
      if (JobBufAdd(&jobs, field))
	 (*return_n_jobs)++;
    }

   *return_job_list = JobBufData(&jobs);
   free(output);
}
#endif        // Linux local parser


/* BSD PARSER - have to parse the following

BSD, HP, and SUN output
Warning: test1 is down: b906ps3 is ready and printing
Warning: no daemon present

root: 1st                                [job 006b906ps3.austin.ibm.com]
	/etc/motd                        421 bytes
root: 2nd                                [job 006b906ps3.austin.ibm.com]
	<File name not available>        421 bytes
*/

int ParseBSDPrintJobs(char *printer, char *jobs,
                      char **return_job_list, int *return_n_jobs)
{
   static JobBuf job_list = { NULL, 0, 0 };
   char *line, *rest, *c, *owner, *hostname, *file_line;
   char *word[MAX_WORDS];
   char jnumber[16];
   char owner_at_host[512];
   const char *field[7];
   const char *na = MESSAGE(NotAvailableL);
   static int first_time = 1;
   int rc = 1;
   int n, i;

#ifdef NO_REGCOMP
   static char *bsd_pattern;
   /*
    * Due to bug in regcmp/regex (bug id 1191772), change to C locale for
    * this parsing work.  And change back at end of procedure.  This workaround
    * appears to be ok since the print service output parsed here is in a
    * "C locale" 8-bit form for inter-machine networking.
    */
   setlocale(LC_ALL, "C"); 

   if (first_time)
    {
      bsd_pattern = regcmp(":.*\\[.*\\]", (char *)NULL);
      first_time = 0;
    }
#else
   static regex_t bsd_pattern;

   if (first_time)
    {
      regcomp(&bsd_pattern, ":.*\\[.*\\]", REG_NOSUB);
      first_time = 0;
    }
#endif

   JobBufReset(&job_list);
   *return_n_jobs = 0;

   // The text comes from a remote lpd, so check every step:
   //   root: 1st                        [job 006b906ps3.austin.ibm.com]
   //   	/etc/motd                        421 bytes
   rest = jobs;
   while ((line = NextLine(&rest)))
    {
      if (!*line)
	 continue;
#ifdef NO_REGCOMP
      if (!regex(bsd_pattern, line))
#else
      if (regexec(&bsd_pattern, line, (size_t)0, NULL, 0))
#endif
       {
	 if (strstr(line, "down"))
	    rc = 0;
	 continue;
       }

      owner = line;
      if (!(c = strchr(line, ':')))
	 continue;
      *c++ = '\0';
      if (!(c = strchr(c, '[')))
	 continue;
      // "[job 006host.domain]": the number, then the host name.
      if ((hostname = strchr(c, ' ')))
	 c = hostname + 1;
      else
	 c += strlen(c);
      for (i = 0; isdigit((unsigned char)*c); c++)
	 if (i < (int)sizeof(jnumber) - 1)
	    jnumber[i++] = *c;
      jnumber[i] = '\0';
      while (*c == ' ')
	 c++;
      hostname = c;
      hostname[strcspn(hostname, ".]")] = '\0';

      // The next non-empty line has the file name and size.
      while ((file_line = NextLine(&rest)) && !*file_line)
	 ;
      n = file_line ? SplitWords(file_line, word, MAX_WORDS) : 0;
      if (n >= 3)
       {
	 field[1] = JoinWords(word, 0, n - 3);	// "... 421 bytes"
	 field[6] = word[n - 2];
       }
      else
       {
	 field[1] = n >= 1 ? word[0] : NULL;
	 field[6] = n >= 2 ? word[1] : NULL;
       }

      field[0] = printer;
      field[2] = jnumber;
      if (*hostname)
       {
	 snprintf(owner_at_host, sizeof(owner_at_host), "%s@%s", owner,
		  hostname);
	 field[3] = owner_at_host;
       }
      else
	 field[3] = owner;
      field[4] = na;
      field[5] = na;
      if (JobBufAdd(&job_list, field))
	 (*return_n_jobs)++;
    }
   *return_job_list = JobBufData(&job_list);

#ifdef NO_REGCOMP
   setlocale(LC_ALL, ""); 
#endif

   return rc;
}

/* AIX version 3 and 4 PARSER - have to parse the following 

 Queue   Dev   Status    Job     Name           From           To            
                         Submitted        Rnk Pri       Blks  Cp          PP %
 ------- ----- --------- ---------        --- ---      ----- ---        ---- --
 bsh     bshde RUNNING   956     STDIN.14937    root           root          
                        08/02/94 09:55:44    1  15          1   1           0  0
                               /var/spool/qdaemon/tOlkCSM

 OR 

 Queue   Dev   Status    Job     Name           From           To            
                         Submitted        Rnk Pri       Blks  Cp          PP %
 ------- ----- --------- ---------        --- ---      ----- ---        ---- --
 john1   lp0   DOWN     
               QUEUED    957     STDIN.14952    root           root          
                        08/02/94 10:17:53    1  15          1   1               
                               /var/spool/qdaemon/tOmgCrx


Also need to parse filenames that are titles: Example, "My Report" below.

               QUEUED    957     My Report      root           root          
                        08/02/94 10:17:53    1  15          1   1               
                               /var/spool/qdaemon/tOmgCrx

*/

int ParseAIXv3PrintJobs(char *_printer, char *jobs,
                        char **return_job_list, int *return_n_jobs)
{
   static JobBuf job_list = { NULL, 0, 0 };
   struct stat statbuff;
   char *line, *rest, *c, *jname, *owner, *path;
   char *word[MAX_WORDS];
   char *w2[8];
   char *w3[1];
   char printer[60];
   char size[32];
   const char *field[7];
   int rc = 1;
   int n, m, i, first = 1;
   long bytes;

   snprintf(printer, sizeof(printer), "%s", _printer ? _printer : "");
   if ((c = strchr(printer, ':')))
      *c = '\0';

   JobBufReset(&job_list);
   *return_n_jobs = 0;

   // Skip the three heading lines.
   rest = jobs;
   for (i = 0; i < 3; i++)
      NextLine(&rest);

   while ((line = NextLine(&rest)))
    {
      if (first && strstr(line, "DOWN"))
	 rc = 0;
      first = 0;

      // "bsh  bshde RUNNING 956  STDIN.14937  root  root" or, under a
      // queue line, "QUEUED 957  My Report  root  root".
      n = SplitWords(line, word, MAX_WORDS);
      if (n < 1)
	 continue;
      i = (!strncmp(word[0], printer, strlen(word[0]))) ? 3 : 1;
      if (n < i + 4)
	 continue;
      field[2] = word[i];
      jname = JoinWords(word, i + 1, n - 3);
      owner = word[n - 2];
      if ((c = strchr(owner, '.')))
	 *c = '\0';

      //   "08/02/94 09:55:44    1  15          1   1           0  0"
      if (!(line = NextLine(&rest)))
	 break;
      m = SplitWords(line, w2, 8);
      field[4] = m > 0 ? w2[0] : NULL;
      field[5] = m > 1 ? w2[1] : NULL;
      bytes = (m > 4 ? atol(w2[4]) : 0) * 512;

      //   "/var/spool/qdaemon/tOlkCSM"
      path = NULL;
      if ((line = NextLine(&rest)) && SplitWords(line, w3, 1) == 1)
	 path = w3[0];
      if (path && strstr(path, jname))
	 jname = path;
      if (G_AIX_LOCAL && path && stat(path, &statbuff) == 0)
	 bytes = (long)statbuff.st_size;
      snprintf(size, sizeof(size), "%ld", bytes);

      field[0] = printer;
      field[1] = jname;
      field[3] = owner;
      field[6] = size;
      if (JobBufAdd(&job_list, field))
	 (*return_n_jobs)++;
    }
   *return_job_list = JobBufData(&job_list);
   return rc;
}

/* AIX version 2 PARSER - have to parse the following

dev  arg         status      request               pp output  % done
---  ----------  ----------  --------------------  ---------  ------
bp0  b906ps5     READY     
bp1  s906ps5     READY     
bp2  lp0         READY     
ts1  t1          OFF       
ts2  t2          OFF       

queue  user               request              blks cops pri  time   to
-----  -----------------  -------------------- ---- ---- ---  -----  --------
ts1    root               /etc/motd               2    1  15  15:57  root    
ts1    root@warpspeed     /etc/rc.afs             3    1  15  16:03  root@war
ts2    root               /.profile               1    1  15  16:05  root    
ts2    root               /.profile               1    1  15  16:06  root    
ts2    root@warpspeed     /etc/rc.afs             3    1  15  16:07  root@war

*/

int ParseAIXv2PrintJobs(char *printer, char *jobs,
                        char **return_job_list, int *return_n_jobs)
{
   static JobBuf job_list = { NULL, 0, 0 };
   char *line, *rest, *c, *device = NULL;
   char *word[8];
   char size[32];
   const char *field[7];
   const char *na = MESSAGE(NotAvailableL);
   int rc = 1;
   int n;

   JobBufReset(&job_list);
   *return_n_jobs = 0;
   *return_job_list = JobBufData(&job_list);
   if (!printer)
      return rc;

   // Skip the two heading lines, then find the device of this queue:
   //   "bp0  b906ps5     READY"
   rest = jobs;
   NextLine(&rest);
   NextLine(&rest);
   while ((line = NextLine(&rest)))
    {
      n = SplitWords(line, word, 3);
      if (n >= 2 && !strcmp(word[1], printer))
       {
	 device = word[0];
	 if (n >= 3 && strstr(word[2], "OFF"))
	    rc = 0;
	 break;
       }
    }
   if (!device)
      return rc;

   //   "ts1    root@warpspeed     /etc/rc.afs   3    1  15  16:03  root@war"
   while ((line = NextLine(&rest)))
    {
      n = SplitWords(line, word, 8);
      if (n < 4 || strcmp(word[0], device))
	 continue;
      if ((c = strchr(word[1], '.')))
	 *c = '\0';
      snprintf(size, sizeof(size), "%ld", atol(word[3]) * 512);
      field[0] = printer;
      field[1] = word[2];
      field[2] = na;
      field[3] = word[1];
      field[4] = na;
      field[5] = n >= 7 ? word[6] : NULL;
      field[6] = size;
      if (JobBufAdd(&job_list, field))
	 (*return_n_jobs)++;
    }
   *return_job_list = JobBufData(&job_list);
   return rc;
}
