// Canvas (the school's site): building the requests and reading the answers.
// The asking itself is done by the platform; this file only knows what to ask
// and what an answer means, so the tests can feed it recorded answers.
#pragma once
#include "nm.h"

// "experiencia21.tec.mx/courses/1" or "https://x.instructure.com/" -> "https://x.instructure.com"
bool canvas_base(const char *typed, char *out, int cap);

enum { CL_NONE, CL_ASSIGNMENT, CL_QUIZ, CL_DISCUSSION };
// A link you copied from Canvas. Gives what it points to and the numbers in it.
int canvas_parse_link(const char *link, i64 *course, i64 *item);

void canvas_url_self(const char *base, char *out, int cap);
void canvas_url_submission(const char *base, i64 course, i64 assignment, char *out, int cap);
void canvas_url_lookup(const char *base, int kind, i64 course, i64 item, char *out, int cap);   // quiz/discussion -> assignment
void canvas_url_planner(const char *base, i64 now, char *out, int cap);

enum {
    CV_DONE,        // submitted, graded or excused: you are free
    CV_NOT_YET,     // Canvas says it is still not handed in
    CV_BAD_TOKEN,   // the token is wrong, expired or was deleted
    CV_NOT_FOUND,   // the course or assignment does not exist for you
    CV_NO_NET,      // no answer at all
    CV_NOT_CANVAS,  // an answer, but a web page instead of data (wrong address, a sign-in page)
    CV_SERVER,      // Canvas had a problem (5xx)
    CV_ODD          // anything else we did not expect
};
int canvas_read_submission(int status, const char *body);
// /users/self: fills the person's name on success.
int canvas_read_self(int status, const char *body, char *name, int cap);
// /courses/:c/quizzes/:q or discussion_topics/:d -> assignment id (0 if ungraded)
int canvas_read_lookup(int status, const char *body, i64 *assignment);
// Planner items: adds or updates tasks, frees the ones already handed in.
// Returns CV_DONE on success, how many items changed in *changed.
int canvas_read_planner(Model *m, int status, const char *body, i64 now, int *changed);
