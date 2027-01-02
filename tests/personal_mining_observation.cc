#include "personal/mining_observation.h"
#include <cassert>

int main()
{
  personal_mining::ZeroNodeWatch watch;
  assert(!watch.Observe(1, 2, 3, std::nullopt, true, 100));
  assert(!watch.Observe(1, 2, 3, 0, false, 100));
  assert(!watch.Observe(1, 2, 0, 0, true, 100));
  assert(!watch.Observe(1, 2, 3, -1, true, 100));
  assert(!watch.Observe(1, 2, 3, 1, true, 100));
  assert(watch.Observe(1, 2, 3, 0, true, 100));
  assert(!watch.Observe(1, 2, 3, 0, true, 159));
  assert(watch.Observe(1, 2, 3, 0, true, 160));
  assert(watch.Observe(1, 2, 4, 0, true, 160));
  assert(!watch.Observe(1, 2, 3, 5, true, 161));
  assert(watch.Observe(1, 2, 3, 0, true, 162));
  watch.Clear();
  assert(watch.Observe(1, 2, 3, 0, true, 163));
}
