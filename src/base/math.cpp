#include "base/math.hpp"

#include <cmath>

extern "C" {
double adam_sin(double x);
double adam_cos(double x);
double adam_atan2(double y, double x);
double adam_exp(double x);
}

namespace adam {

double sin(double x) { return adam_sin(x); }
double cos(double x) { return adam_cos(x); }
double atan2(double y, double x) { return adam_atan2(y, x); }
double exp(double x) { return adam_exp(x); }
double acos(double x) { return adam_atan2(std::sqrt((1 - x) * (1 + x)), x); }

}  // namespace adam
