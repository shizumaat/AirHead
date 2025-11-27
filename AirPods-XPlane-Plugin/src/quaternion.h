#pragma once
#include <cmath>

namespace {
  constexpr double PI = 3.14159265358979323846264338327950288;
}

struct eulerd { double roll, pitch, yaw; };

struct quatd {
  double w,x,y,z;

  static quatd identity(){ return {1,0,0,0}; }
  quatd() = default;
  quatd(double W,double X,double Y,double Z): w(W),x(X),y(Y),z(Z) {}

  // Conjugate (for unit quats, this is the inverse)
  quatd conjugate() const { return {w,-x,-y,-z}; }

  // Quaternion multiply (this * b)
  quatd operator*(const quatd& b) const {
    return {
      w*b.w - x*b.x - y*b.y - z*b.z,
      w*b.x + x*b.w + y*b.z - z*b.y,
      w*b.y - x*b.z + y*b.w + z*b.x,
      w*b.z + x*b.y - y*b.x + z*b.w
    };
  }

  // Normalize (defensive)
  quatd normalized() const {
    double n = std::sqrt(w*w + x*x + y*y + z*z);
    if (n == 0.0) return identity();
    return { w/n, x/n, y/n, z/n };
  }

  // ZYX → roll(X), pitch(Y), yaw(Z)
  eulerd toEuler() const {
    double sinr_cosp = 2*(w*x + y*z);
    double cosr_cosp = 1 - 2*(x*x + y*y);
    double roll = std::atan2(sinr_cosp, cosr_cosp);

    double sinp = 2*(w*y - z*x);
    double pitch = std::abs(sinp) >= 1 ? std::copysign(PI/2, sinp) : std::asin(sinp);

    double siny_cosp = 2*(w*z + x*y);
    double cosy_cosp = 1 - 2*(y*y + z*z);
    double yaw = std::atan2(siny_cosp, cosy_cosp);

    return {roll, pitch, yaw};
  }
};

static inline double rad2deg(double r){ return r * (180.0/PI); }