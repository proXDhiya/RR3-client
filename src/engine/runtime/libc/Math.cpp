// math.h: doubles and floats come in v0 and v1 and go back in v0.
#include <cmath>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {

void installMath(Runtime& r) {
  using D1 = double (*)(double);
  using F1 = float (*)(float);
  for (auto [name, function] : {std::pair<const char*, D1>{"sin", std::sin},
                                {"cos", std::cos},
                                {"acos", std::acos},
                                {"log", std::log},
                                {"exp2", std::exp2}}) {
    r.function(name, [function](Call& c) { c.returnsDouble(function(c.d(0))); });
  }
  for (auto [name, function] : {std::pair<const char*, F1>{"sinf", std::sin},
                                {"cosf", std::cos},
                                {"tanf", std::tan},
                                {"acosf", std::acos},
                                {"asinf", std::asin},
                                {"atanf", std::atan},
                                {"expf", std::exp},
                                {"exp2f", std::exp2},
                                {"logf", std::log},
                                {"log10f", std::log10}}) {
    r.function(name, [function](Call& c) { c.returnsFloat(function(c.f(0))); });
  }
  r.function("atan2", [](Call& c) { c.returnsDouble(std::atan2(c.d(0), c.d(1))); });
  r.function("pow", [](Call& c) { c.returnsDouble(std::pow(c.d(0), c.d(1))); });
  r.function("fmod", [](Call& c) { c.returnsDouble(std::fmod(c.d(0), c.d(1))); });
  r.function("atan2f", [](Call& c) { c.returnsFloat(std::atan2(c.f(0), c.f(1))); });
  r.function("powf", [](Call& c) { c.returnsFloat(std::pow(c.f(0), c.f(1))); });
  r.function("fmodf", [](Call& c) { c.returnsFloat(std::fmod(c.f(0), c.f(1))); });
  r.function("nextafterf", [](Call& c) { c.returnsFloat(std::nextafter(c.f(0), c.f(1))); });
  r.function("ldexp", [](Call& c) { c.returnsDouble(std::ldexp(c.d(0), c.i32(0))); });
  r.function("frexp", [](Call& c) { c.returnsDouble(std::frexp(c.d(0), c.pointer<int>(0))); });
  r.function("modf", [](Call& c) { c.returnsDouble(std::modf(c.d(0), c.pointer<double>(0))); });
  r.function("modff", [](Call& c) { c.returnsFloat(std::modf(c.f(0), c.pointer<float>(0))); });
  r.function("sincosf", [](Call& c) {
    *c.pointer<float>(0) = std::sin(c.f(0));
    *c.pointer<float>(1) = std::cos(c.f(0));
  });
}

}  // namespace rr3::engine::libc
