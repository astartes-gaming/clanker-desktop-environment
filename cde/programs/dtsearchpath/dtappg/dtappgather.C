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
/*******************************************************************
**  (c) Copyright Hewlett-Packard Company, 1990, 1991, 1992, 1993.
**  All rights are reserved.  Copying or other reproduction of this
**  program except for archival purposes is prohibited without prior
**  written consent of Hewlett-Packard Company.
********************************************************************
****************************<+>*************************************/
/*******************************************************************
 *
 *  File:              dtappgather.C
 *
 *  Purpose:           Create the Application Manager
 *                     the desktop components.
 *
 *  Description:       dtappgather is invoked by the Xsession file at
 *                     user login.  It collects the application groups
 *                     and subdirectories that are to appear in the
 *                     user's Application Manager view.
 *
 *                     It is also invoked by the "ReloadApps" action.
 *
 *  Product:           @(#)Common Desktop Environment 1.0          
 *
 *  Revision:          $TOG: dtappgather.C /main/9 1998/12/14 17:38:54 mgreess $
 *
 ********************************************************************/

/********************************************************************
 *
 *  Environment variables used by this utility
 *
 *  DTMOUNTPOINT
 *     Default may be vendor specific:  /nfs
 *
 *  DTAPPSEARCHPATH
 *     Default:  $HOME/.dt,/etc/dt/appconfig,/usr/dt/appconfig
 *     Set at login by the dtsearchpath utility.
 *
 *  HOME
 *     No default.
 *     Set by the dtlogin program.
 *
 *  DISPLAY
 *     No default.
 *     Set by the dtlogin program.
 *
 *  TARGET_APPMAN_DIR
 *     Default:	/var/dt/appconfig/appmanager/$DTUSERSESSION
 *     Set within this utility.
 *
 ****************************************************************************/
#include "Options.h"
#include "dtappgather.h"
#include "DirIterator.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <iostream>
#include <fstream>
#include <map>
#include <string>
#include <vector>

Options * options;

/********************************************************************
 *
 *  Installed-application check
 *
 *	The appmanager groups list every application CDE knows an
 *	action for, installed or not.  Read the action database (the
 *	*.dt files on DTDATABASESEARCHPATH) and remember, per action,
 *	the program its EXEC_STRING starts, so that entries for
 *	programs that are not installed can be left out.
 *
 *	The check only hides an entry when it is sure: an action with
 *	no definition, a TT_MSG action, or an EXEC_STRING that does not
 *	start with a plain program name (quotes, %Arg%, $VAR...) all
 *	count as available.  Shell wrappers ("sh -c '...'") count as
 *	available too, since sh is found.
 *
 ********************************************************************/

struct ActionDef {
    std::string type;		// COMMAND, MAP, TT_MSG...
    std::string exec;		// EXEC_STRING
    std::string mapTo;		// MAP_ACTION
};

static std::map<std::string, std::vector<ActionDef> > actionDefs;

static std::string Trim(const std::string & s)
{
    std::string::size_type b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos)
	return "";
    std::string::size_type e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

static void ParseDtFile(const std::string & file)
{
    std::ifstream in(file.c_str());
    if (!in)
	return;

    // Join "\"-continued lines into one logical line each.
    std::vector<std::string> lines;
    std::string line, cur;
    while (std::getline(in, line)) {
	if (!line.empty() && line[line.size() - 1] == '\\') {
	    cur += line.substr(0, line.size() - 1) + " ";
	    continue;
	}
	lines.push_back(cur + line);
	cur.clear();
    }

    std::string name;		// action being read, "" outside one
    bool inBlock = false;
    ActionDef def;

    for (size_t i = 0; i < lines.size(); i++) {
	std::string l = Trim(lines[i]);
	if (l.empty() || l[0] == '#')
	    continue;

	if (!inBlock) {
	    if (l.compare(0, 7, "ACTION ") == 0 ||
		l.compare(0, 7, "ACTION\t") == 0) {
		name = Trim(l.substr(7));
		std::string::size_type sp = name.find_first_of(" \t{");
		if (sp != std::string::npos)
		    name.erase(sp);
		def = ActionDef();
		if (l.find('{') != std::string::npos)
		    inBlock = !name.empty();
	    }
	    else if (l[0] == '{' && !name.empty())
		inBlock = true;
	    else
		name.clear();
	    continue;
	}

	if (l[0] == '}') {
	    actionDefs[name].push_back(def);
	    inBlock = false;
	    name.clear();
	    continue;
	}

	std::string::size_type sp = l.find_first_of(" \t");
	std::string key = l.substr(0, sp);
	std::string val = sp == std::string::npos ? "" : Trim(l.substr(sp));
	if (key == "TYPE")
	    def.type = val;
	else if (key == "EXEC_STRING")
	    def.exec = val;
	else if (key == "MAP_ACTION")
	    def.mapTo = val;
    }
}

static void LoadActionDatabase(CDEEnvironment * user)
{
    const char * env = getenv("DTDATABASESEARCHPATH");
    std::string sp = env && *env ? env :
	CDE_CONFIGURATION_TOP "/appconfig/types/%L,"
	CDE_DATA_TOP "/appconfig/types/%L,"
	CDE_DATA_TOP "/appconfig/types/C";
    std::string lang = user->OS()->LANG().data();

    std::string::size_type start = 0;
    while (start <= sp.size()) {
	std::string::size_type end = sp.find_first_of(",:", start);
	if (end == std::string::npos)
	    end = sp.size();
	std::string dir = Trim(sp.substr(start, end - start));
	start = end + 1;

	if (dir.empty() || dir[0] != '/')
	    continue;			// "host:" forms are not ours to read
	std::string::size_type pl = dir.find("%L");
	if (pl != std::string::npos) {
	    if (lang.empty() || lang == "C")
		continue;
	    dir.replace(pl, 2, lang);
	}

	DIR * d = opendir(dir.c_str());
	if (!d)
	    continue;
	struct dirent * e;
	while ((e = readdir(d)) != NULL) {
	    std::string f(e->d_name);
	    if (f.size() > 3 && f.compare(f.size() - 3, 3, ".dt") == 0)
		ParseDtFile(dir + "/" + f);
	}
	closedir(d);
    }
}

static bool ProgramFound(const std::string & prog)
{
    struct stat st;

    if (prog.find('/') != std::string::npos)
	return access(prog.c_str(), X_OK) == 0 &&
	       stat(prog.c_str(), &st) == 0 && S_ISREG(st.st_mode);

    const char * path = getenv("PATH");
    std::string p = path ? path : "/usr/bin:/bin";
    std::string::size_type start = 0;
    while (start <= p.size()) {
	std::string::size_type end = p.find(':', start);
	if (end == std::string::npos)
	    end = p.size();
	std::string dir = p.substr(start, end - start);
	start = end + 1;
	std::string full = (dir.empty() ? "." : dir) + "/" + prog;
	if (access(full.c_str(), X_OK) == 0 &&
	    stat(full.c_str(), &st) == 0 && S_ISREG(st.st_mode))
	    return true;
    }
    return false;
}

static bool CommandAvailable(const std::string & exec)
{
    std::string e = Trim(exec);
    std::string prog;

    if (!e.empty() && e[0] == '"') {
	// "/path/with spaces/app" ... as dtappadd writes it
	std::string::size_type q = e.find('"', 1);
	if (q == std::string::npos)
	    return true;
	prog = e.substr(1, q - 1);
	if (prog.find_first_of("%$`\\") != std::string::npos)
	    return true;
	return prog.empty() || ProgramFound(prog);
    }

    std::string::size_type sp = e.find_first_of(" \t");
    prog = e.substr(0, sp);

    // Anything but a plain word or path is beyond a simple check.
    if (prog.empty() ||
	prog.find_first_of("%'\"`$\\;|&<>(){}=*?[~") != std::string::npos)
	return true;
    return ProgramFound(prog);
}

static bool ActionAvailable(const std::string & name, int depth = 0)
{
    std::map<std::string, std::vector<ActionDef> >::const_iterator it =
	actionDefs.find(name);
    if (it == actionDefs.end() || depth > 8)
	return true;			// unknown: do not hide it

    for (size_t i = 0; i < it->second.size(); i++) {
	const ActionDef & d = it->second[i];
	if (d.type == "MAP") {
	    if (d.mapTo.empty() || ActionAvailable(d.mapTo, depth + 1))
		return true;
	}
	else if (d.type.empty() || d.type == "COMMAND") {
	    if (d.exec.empty() || CommandAvailable(d.exec))
		return true;
	}
	else
	    return true;		// TT_MSG and other kinds
    }
    return false;
}

/*
 * The per-session directory name comes from $DTUSERSESSION, which the
 * user controls.  Accept only a plain name: letters, digits, ".", "_",
 * "-" and ":", and never "." or "..".
 */
static int SafeSessionName(const char * name)
{
    const char * p;

    if (!name || !*name || strlen(name) > 200 ||
        strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
        return 0;
    for (p = name; *p; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
              (*p >= '0' && *p <= '9') ||
              *p == '.' || *p == '_' || *p == '-' || *p == ':'))
            return 0;
    return 1;
}

/*
 * Shared directories that every user's session writes into.  Like /tmp
 * they are world-writable with the sticky bit, so dtappgather does not
 * need root to create a user's own subdirectory.
 */
static void EnsureSharedDir(const char * path, mode_t mode)
{
    struct stat st;

    if (lstat(path, &st) != 0) {
        if (mkdir(path, mode) == 0)
            (void) chmod(path, mode);
    }
    else if (S_ISDIR(st.st_mode) && st.st_uid == 0 &&
             (st.st_mode & 07777) != mode)
        (void) chmod(path, mode);
}

/*
 * Clanker: the session directories live in sticky, world-writable
 * directories, so another user can create one first.  Only use one
 * that is ours and that nobody else can write; never follow another
 * user's directory (or a link).  "missingOk" says whether a missing one
 * is acceptable (before we create it).
 */
static void
RequireOwnSessionDir(const char * path, int missingOk)
{
    struct stat st;

    if (lstat(path, &st) != 0) {
        if (missingOk)
            return;
        std::cerr << "dtappgather: cannot create " << path << std::endl;
        exit(1);
    }
    if (!S_ISDIR(st.st_mode) || st.st_uid != getuid() ||
        (!missingOk && (st.st_mode & 022) != 0)) {
        std::cerr << "dtappgather: " << path
                  << " belongs to another user or is writable by others;"
                  << " not gathering applications into it" << std::endl;
        exit(1);
    }
}

void LegacyCleanUp
	(
	CDEEnvironment * user
	)
{
    //XXX:
    // For now, remove the old ApplicationManager subdirectory
    // so that we don't leave old CDE users with extra baggage
    // under $HOME.

    CString targetAppmanDir (user->HOME() + ".dt/ApplicationManager");

    if (user->OS()->isDirectory(targetAppmanDir) &&
        0 == user->OS()->isLink(targetAppmanDir)) {

	user->OS()->changePermissions(targetAppmanDir,0777);
	user->OS()->removeDirectory(targetAppmanDir);
    }
}

AppManagerDirectory::AppManagerDirectory
	(
	CDEEnvironment * user,
	const CString &  app
	) : user_(user),
	    langVersionFound(0),
	    appsp_(app)
{
    // Set the users Application Manager subdirectory

    CString userhostdir = user->UserHostDir();

    // DTUSERSESSION names a directory under
    // /var/dt/appconfig/appmanager: anything but a plain name ("/",
    // "..", shell characters) would let it reach elsewhere.
    if (userhostdir.isNull() || !SafeSessionName(userhostdir.data()))
    {
	// Clanker: one per user, not a name every user shares
	char generic[64];

	sprintf(generic, "generic-uid%lu-0", (unsigned long) getuid());
	userhostdir = generic;
    }

    dirname_ = CDE_LOGFILES_TOP "/appconfig/appmanager/";
    dirname_ += userhostdir;

    RequireOwnSessionDir(dirname_.data(), 1);
    if (user->OS()->isDirectory(dirname_) &&
        0 == user->OS()->isLink(dirname_)) {

	user->OS()->changeOwnerGroup(dirname_,"","");
	user->OS()->changePermissions(dirname_,0755);
	user->OS()->removeFiles(dirname_, "^[.]~");
	user->OS()->removeDeadLinks(dirname_);
	if (!options->Retain())
	    user->OS()->removeFiles(dirname_, ".");
	else
	    RemoveGroupDirs();	// rebuilt below with current installs
    }
    else {

	// Make /var/dt/appconfig/appmanager directories if not present
	// 
	// Make user session subdirectory under /var/dt/appconfig/appmanager

	CString dir(dirname_);
	dir.replace("/" + userhostdir,"");
	if (!user->OS()->isDirectory(dir)) {	// does appmanager exist?
	    dir.replace("/appmanager","");
	    if (!user->OS()->isDirectory(dir)) {   // does appconfig exist?
		dir.replace("/appconfig","");
	        if (!user->OS()->isDirectory(dir)) {   // does dt exist?
		    dir.replace("/dt","");
		    if (!user->OS()->isDirectory(dir)) {  // does /var exist?
			user->OS()->MakeDirectory(dir,0755);
			user->OS()->changeOwnerGroup(dir,"root","bin");
			user->OS()->changePermissions(dir,0755);
		    }
		    dir += "/dt";
		    user->OS()->MakeDirectory(dir,0755);
		    user->OS()->changeOwnerGroup(dir,"root","bin");
		    user->OS()->changePermissions(dir,0755);
		}
		dir += "/appconfig";
		user->OS()->MakeDirectory(dir,0755);
		user->OS()->changeOwnerGroup(dir,"bin","bin");
		user->OS()->changePermissions(dir,0755);
	    }
	    dir += "/appmanager";
	    user->OS()->MakeDirectory(dir,0755);
	    user->OS()->changeOwnerGroup(dir,"bin","bin");
	    user->OS()->changePermissions(dir,0755);
	}
	user->OS()->MakeDirectory(dirname_,0755);
	user->OS()->changeOwnerGroup(dirname_,"","");
    }
    RequireOwnSessionDir(dirname_.data(), 0);

    // Make /var/dt/tmp directory if not present

    CString tmp(CDE_LOGFILES_TOP "/tmp/");
    if (!user->OS()->isDirectory(tmp)) {  // does tmp exist?
	user->OS()->MakeDirectory(tmp,0755);
	user->OS()->changeOwnerGroup(tmp,"root","bin");
	user->OS()->changePermissions(tmp,0755);
    }

    tmp += userhostdir;
    RequireOwnSessionDir(tmp.data(), 1);
    if (!user->OS()->isDirectory(tmp)) {  // does tmp/$DTUSERSESSION exist?
	user->OS()->MakeDirectory(tmp, 0755);
	user->OS()->changeOwnerGroup(tmp,"","");
	user->OS()->changePermissions(tmp,0755);
    }
    RequireOwnSessionDir(tmp.data(), 0);
}


/********************************************************************
 * 
 *  TraversePath()
 *
 * 	Parse a given search path, using comma (,) and colon (:) as
 *      delimiters.  Pass each path element to another function.
 ********************************************************************/

void AppManagerDirectory::TraversePath()
{
    if (!appsp_.isNull()) {
	CTokenizedString subpath(appsp_,":");
	CString dir = subpath.next();
	while (!dir.isNull()) {
	    GatherAppsFromASearchElement (dir);
	    dir = subpath.next();
	    if (langVersionFound && dir == CDE_DATA_TOP "/appconfig/appmanager/C")
		dir = subpath.next();
	}
    }
}

/********************************************************************
 * 
 *  goodFile()
 *
 * 	Ignore '.' and '..' and make sure file doesn't exist.
 *
 ********************************************************************/

int AppManagerDirectory::goodFile
	(
	const CString & path,
	const CString & fname
	) const
{
    if (fname == "." || fname == "..")
	return 0;

    CString filnam(path + "/" + fname);

    if (user_->OS()->FileExists(filnam))
	return 0;

    return 1;
}


/*********************************************************************
 *
 *  RemoveGroupDirs()
 *
 *	Group folders are real directories that GatherGroup() fills;
 *	older versions linked the whole group instead.  "dtappgather -r"
 *	(ReloadApps) keeps the session directory, so drop both kinds to
 *	rebuild them and pick up programs installed or removed since
 *	login.  Links to plain files are left alone.
 *
 *********************************************************************/

void AppManagerDirectory::RemoveGroupDirs()
{
    DirectoryIterator iter (dirname_);
    struct dirent * direntry;
    std::vector<CString> groups;

    while ((direntry = iter())) {
	CString dname(direntry->d_name);
	if (dname == "." || dname == "..")
	    continue;
	CString full(dirname_ + "/" + dname);
	if (user_->OS()->isDirectory(full))
	    groups.push_back(full);
    }
    for (size_t i = 0; i < groups.size(); i++) {
	if (user_->OS()->isLink(groups[i])) {
	    (void) unlink(groups[i].data());
	    continue;
	}
	user_->OS()->changePermissions(groups[i], 0755);
	user_->OS()->removeDirectory(groups[i]);
    }
}

/*********************************************************************
 *
 *  GatherGroup()
 *
 *	Make the group folder (Desktop_Tools, Games...) a directory of
 *	its own and link in only the entries whose action can run, so
 *	the Application Manager does not offer programs that are not
 *	installed.  A group left with nothing to show is dropped.
 *
 *	A group found in several search path elements is merged: the
 *	user's ~/.dt/appmanager/Desktop_Apps adds to the system group
 *	instead of hiding it, and on a name clash the entry found first
 *	(the user's) is the one shown.
 *
 *********************************************************************/

void AppManagerDirectory::GatherGroup
	(
	const CString & source,
	const CString & target
	)
{
    if (actionDefs.empty())
	LoadActionDatabase(user_);

    if (!user_->OS()->isDirectory(target))
	user_->OS()->MakeDirectory(target, 0755);
    if (!user_->OS()->isDirectory(target) || user_->OS()->isLink(target))
	return;

    DirectoryIterator iter (source);
    struct dirent * direntry;
    int shown = 0;

    while ((direntry = iter())) {
	CString dname(direntry->d_name);
	if (direntry->d_name[0] == '.')
	    continue;			// ".", "..", .gitignore...
	CString full(source + "/" + dname);
	if (!goodFile(target, dname))
	    continue;			// an earlier element has it
	if (user_->OS()->isFile(full) && !ActionAvailable(direntry->d_name))
	    continue;
	user_->OS()->symbolicLink(full, target + "/" + dname);
	shown++;
    }

    if (!shown)
	(void) rmdir(target.data());	// fails, as it should, if not empty
}

/*********************************************************************
 *
 *  GatherAppsFromASearchElement()
 *
 * 	Given search path element (host name or path name), construct
 *      the appropriate path for the various desktop subsystems.
 *
 *      A path is constructed so that each element is appended to
 *      the tail.
 *********************************************************************/
void AppManagerDirectory::GatherAppsFromASearchElement
	(
	const CString & path
	) 
{
    if (path.length()) {
	CString source(path);
	if (source.contains("/%L")) {
	    if (user_->OS()->LANG() != "C") {
		source.replace("%L",user_->OS()->LANG());
		if (!user_->OS()->isDirectory(source))
		     return;
		if (source.contains(CDE_DATA_TOP "/appconfig/appmanager/"))
		    langVersionFound = 1;
	    }
	    else
		return;
	}

	else if (!user_->OS()->isDirectory(source))
	    return;

	DirectoryIterator iter (source);
	struct dirent * direntry;

	user_->OS()->setUserId();

	while (direntry = iter()) {
	    CString dname(direntry->d_name);
	    if (dname == "." || dname == "..")
		continue;
	    if (user_->OS()->isDirectory(source + "/" + dname)) {
		CString target(dirname_ + "/" + dname);
		// New, or a group an earlier element started: merge into it.
		if (goodFile(dirname_, dname) ||
		    (user_->OS()->isDirectory(target) &&
		     !user_->OS()->isLink(target)))
		    GatherGroup(source + "/" + dname, target);
	    }
	    else if (user_->OS()->isFile(source + "/" + dname))
		if (goodFile(dirname_, dname))
		    user_->OS()->symbolicLink (source + "/" + dname,
					       dirname_ + "/" + dname);
	}

	user_->OS()->setUserId();
    }
}

int main (int argc, char **argv)
{
    /*
     * Old installations made dtappgather setuid root.  It now needs root
     * only to create the shared directories (sticky, world-writable), so
     * do that and drop root for good before reading the environment or
     * touching anything the user can influence.
     */
    if (geteuid() == 0 && getuid() != 0) {
        EnsureSharedDir(CDE_LOGFILES_TOP, 0755);
        EnsureSharedDir(CDE_LOGFILES_TOP "/appconfig", 0755);
        EnsureSharedDir(CDE_LOGFILES_TOP "/appconfig/appmanager", 01777);
        EnsureSharedDir(CDE_LOGFILES_TOP "/tmp", 01777);
        if (setgid(getgid()) != 0 || setuid(getuid()) != 0 ||
            setuid(0) == 0) {
            std::cerr << "dtappgather: cannot drop privileges" << std::endl;
            return 1;
        }
    }

    options = new Options(argc, argv);

    UnixEnvironment * os = new UnixEnvironment;

    CDEEnvironment * user = new CDEEnvironment(0, os);

    LegacyCleanUp(user);

    CString app(getenv("DTAPPSEARCHPATH"));

    AppManagerDirectory * appman = new AppManagerDirectory(user, app);
    appman->TraversePath();

    user->OS()->changePermissions((*appman)(),0555);

    return 0;
}
