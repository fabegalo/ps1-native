#pragma once
#include "guest.h"
#include "precise.h"
struct Gte {
  u32 d[32]{}, c[32]{};
  Precise* precise = nullptr;           // told every projected vertex, answers nothing
  s32 across = 4096;                    // 4096 on the console; less moves every vertex towards the middle, for a wide picture
  u32 readData(u32 n) const;
  u32 readControl(u32 n) const { return c[n]; }
  void writeData(u32 n, u32 v);
  void writeControl(u32 n, u32 v);
  void run(u32 command);
};
