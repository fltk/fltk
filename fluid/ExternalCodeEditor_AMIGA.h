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

#ifndef _EXTCODEEDITOR_H
#define _EXTCODEEDITOR_H

#include <FL/Fl.H>

#include <time.h>

#include <string>

// A command in a Shell of its own, which goes on while FLUID does. Its output is in a file.
class Amiga_Job {
  std::string base_;
public:
  bool start(const char *command);            // one line or more, as in a script
  bool done() const;                          // it has ended, or there was none
  const char *output() const { return output_.c_str(); }
  void clear();                               // removes its files
private:
  std::string output_;
};

class ExternalCodeEditor {
  Amiga_Job job_;
  bool open_;
  time_t file_mtime_;
  long file_size_;
  char *filename_;
  void set_filename(const char *val);
  bool changed();
public:
  ExternalCodeEditor();
  ~ExternalCodeEditor();
  int is_editing() { return open_; }
  int reap_editor(int *reaped = 0);           // -2: none is open, 0: it still is, 1: it has ended
  void close_editor();
  const char *filename() { return filename_; }
  int open_editor(const char *editor_cmd, const char *code);
  int handle_changes(const char **code, int force = 0);
  int remove_tmpfile();
  static void start_update_timer();
  static void stop_update_timer();
  static const char *tmpdir_name();
  static void tmpdir_clear();
  static int editors_open();
  static void set_update_timer_callback(Fl_Timeout_Handler);
};

#endif /*_EXTCODEEDITOR_H */
