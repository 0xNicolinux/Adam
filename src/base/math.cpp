#include "base/math.hpp"

extern "C" {
double adam_sin(double x);
double adam_cos(double x);
double adam_atan2(double y, double x);
}

namespace adam {

double sin(double x) { return adam_sin(x); }
double cos(double x) { return adam_cos(x); }
double atan2(double y, double x) { return adam_atan2(y, x); }

}  // namespace adam
