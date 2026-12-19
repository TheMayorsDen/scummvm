#ifndef COMMON_VMACH_H
#define COMMON_VMACH_H

#include "common/array.h"
#include "common/str.h"

namespace Common {

class VarReader {
public:
virtual ~VarReader() {}
virtual int readVar(int id) = 0;
virtual int readOwner(int obj) { return 0; }
};

class VMAchievements {
public:
struct Cond { int var; int op; int value; bool owner; };
struct Ach  { String id, title; int points; Array<Cond> all; bool unlocked; };

bool load(const String &gameId);
String poll(VarReader *r);
void dumpChanges(VarReader *r, int maxVar);

private:
Array<Ach> _list;
Array<int> _last;
bool check(const Ach &a, VarReader *r);
String unlock(Ach &a);
};

} // namespace Common

#endif
