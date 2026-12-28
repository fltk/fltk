//
// External code editor and shell commands on AmigaOS 4, MorphOS and AROS
//
// Copyright 2026 by Bill Spitzak and others.
//
// This library is free software. Distribution and use rights are outlined in
// the file "COPYING" which should have been included with this file.  If this
// file is missing or damaged, see the license at:
//
//     https://www.fltk.org/COPYING.php
//
// Please see the following page on how to report bugs and issues:
//
//     https://www.fltk.org/bugs.php
//

// The editor has to stay until its window is closed, as CED does with -KEEPIO, and Ed always. One that returns at once leaves the text as it was.

#include "ExternalCodeEditor_AMIGA.h"

#include <FL/fl_ask.H>
#include <FL/fl_string_functions.h>

#include "fluid.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef __USE_INLINE__
#define __USE_INLINE__
#endif
#include <dos/dostags.h>
#include <exec/tasks.h>
#include <proto/dos.h>
#include <proto/exec.h>

#ifdef __AROS__
typedef IPTR IPTR_;
#else
typedef ULONG IPTR_;
#endif

static int L_editors_open = 0;
static Fl_Timeout_Handler L_update_timer_cb = 0;

static bool there(const std::string &file) {
  struct stat s;
  return ::stat(file.c_str(), &s) == 0;
}

// ---- a command

bool Amiga_Job::start(const char *command) {
  static int number = 0;
  char b[64];
  snprintf(b, sizeof b, "T:fluid-%lx-%d", (unsigned long)FindTask(0), ++number);
  clear();
  base_ = b;
  output_ = base_ + ".out";
  const std::string script = base_ + ".script";
  FILE *f = fopen(script.c_str(), "w");
  if (!f) { base_.clear(); return false; }
  // a command that fails does not stop the script: its last line says that all of it is over
  fprintf(f, "FailAt 2000000000\n%s\nEcho >%s.done \"\"\n", command, base_.c_str());
  const bool written = fclose(f) == 0;
  BPTR in = Open((STRPTR)"NIL:", MODE_OLDFILE), out = Open((STRPTR)output_.c_str(), MODE_NEWFILE);
  const std::string line = "Execute " + script;
  if (written && in && out &&
#ifdef __amigaos4__
      SystemTags(line.c_str(),
#else
      SystemTags((STRPTR)line.c_str(),
#endif
                 SYS_Input, (IPTR_)in, SYS_Output, (IPTR_)out, SYS_Asynch, TRUE, NP_StackSize, 262144, TAG_DONE) != -1)
    return true;   // (the files are closed by the system)
  if (in) Close(in);
  if (out) Close(out);
  clear();
  return false;
}

bool Amiga_Job::done() const { return base_.empty() || there(base_ + ".done"); }

void Amiga_Job::clear() {
  if (base_.empty()) return;
  ::unlink((base_ + ".script").c_str());
  ::unlink((base_ + ".done").c_str());
  ::unlink(output_.c_str());
  base_.clear();
}

// ---- the editor

ExternalCodeEditor::ExternalCodeEditor() : open_(false), file_mtime_(0), file_size_(0), filename_(0) {}
ExternalCodeEditor::~ExternalCodeEditor() {
  close_editor();
  set_filename(0);
}

void ExternalCodeEditor::set_filename(const char *val) {
  if (filename_) free(filename_);
  filename_ = val ? fl_strdup(val) : 0;
}

// Its time or size is not what it was. Remembers the new ones
bool ExternalCodeEditor::changed() {
  struct stat s;
  if (!filename_ || ::stat(filename_, &s) != 0) return false;
  const bool other = s.st_mtime != file_mtime_ || (long)s.st_size != file_size_;
  file_mtime_ = s.st_mtime;
  file_size_ = (long)s.st_size;
  return other;
}

// 1: "code" is the new text, to be freed. 0: nothing new. -1: it cannot be read
int ExternalCodeEditor::handle_changes(const char **code, int force) {
  code[0] = 0;
  if (!open_ || !(changed() || force)) return 0;
  FILE *f = fopen(filename_, "rb");
  if (!f) return -1;
  char *text = (char *)malloc(file_size_ + 1);
  const size_t n = text ? fread(text, 1, file_size_, f) : 0;
  const bool good = text && !ferror(f);
  fclose(f);
  if (!good) { free(text); return -1; }
  text[n] = 0;
  code[0] = text;
  return 1;
}

int ExternalCodeEditor::remove_tmpfile() {
  if (!filename_) return 0;
  if (there(filename_) && ::unlink(filename_) != 0) {
    fl_alert("WARNING: Can't delete '%s': %s", filename_, strerror(errno));
    return -1;
  }
  set_filename(0);
  file_mtime_ = 0;
  file_size_ = 0;
  return 1;
}

int ExternalCodeEditor::reap_editor(int *reaped) {
  if (reaped) *reaped = 0;
  if (!open_) return -2;
  if (!job_.done()) return 0;
  open_ = false;
  job_.clear();
  remove_tmpfile();
  if (reaped) *reaped = 1;
  if (--L_editors_open <= 0) stop_update_timer();
  return 1;
}

void ExternalCodeEditor::close_editor() {   // a program cannot be stopped from outside here: only its user can do that
  while (open_ && reap_editor() == 0)
    fl_message("Please close the external editor:\n%s", filename_);
}

const char *ExternalCodeEditor::tmpdir_name() {
  static char name[40];
  if (!name[0]) snprintf(name, sizeof name, "T:fluid-edit-%lx", (unsigned long)FindTask(0));
  return name;
}
void ExternalCodeEditor::tmpdir_clear() { if (there(tmpdir_name())) ::rmdir(tmpdir_name()); }

int ExternalCodeEditor::open_editor(const char *editor_cmd, const char *code) {
  if (open_ && reap_editor() == 0) {
    fl_alert("Editor Already Open\n  file='%s'", filename_);
    return 0;
  }
  if (!there(tmpdir_name()) && ::mkdir(tmpdir_name(), 0777) != 0) {
    fl_alert("can't create directory '%s': %s", tmpdir_name(), strerror(errno));
    return -1;
  }
  char path[512];
  snprintf(path, sizeof path, "%s/%lx%s", tmpdir_name(), (unsigned long)this, g_project.code_file_name.c_str());
  FILE *f = fopen(path, "wb");
  if (f && code) fwrite(code, 1, strlen(code), f);
  if (!f || fclose(f) != 0) {
    fl_alert("ERROR: couldn't write '%s': %s", path, strerror(errno));
    return -1;
  }
  set_filename(path);
  changed();
  if (!job_.start((std::string(editor_cmd) + " \"" + path + "\"").c_str())) {
    fl_alert("Can't start the external editor: %s", editor_cmd);
    remove_tmpfile();
    return -1;
  }
  open_ = true;
  if (L_editors_open++ == 0) start_update_timer();
  return 0;
}

void ExternalCodeEditor::start_update_timer() {
  if (L_update_timer_cb && !Fl::has_timeout(L_update_timer_cb)) Fl::add_timeout(2.0, L_update_timer_cb);
}
void ExternalCodeEditor::stop_update_timer() { if (L_update_timer_cb) Fl::remove_timeout(L_update_timer_cb); }
void ExternalCodeEditor::set_update_timer_callback(Fl_Timeout_Handler cb) { L_update_timer_cb = cb; }
int ExternalCodeEditor::editors_open() { return L_editors_open; }
