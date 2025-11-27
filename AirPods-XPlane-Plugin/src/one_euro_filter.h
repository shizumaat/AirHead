
#pragma once
#include <cmath>
struct OneEuroFilter {
  static constexpr double PI = 3.14159265358979323846264338327950288;
  double dt, minCutoff, beta, dcutoff;
  double xPrev=0, dxPrev=0; bool inited=false;
  OneEuroFilter(double dt_, double minC, double b, double d=1.0)
    : dt(dt_), minCutoff(minC), beta(b), dcutoff(d) {}
  static double alpha(double dt,double cutoff){
    double tau=1.0/(2*PI*cutoff); return 1.0/(1.0+tau/dt);
  }
  void setDt(double dt_){ dt = dt_; }
  void setParams(double minC, double b){ minCutoff = minC; beta = b; }
  void reset(double x){ xPrev = x; dxPrev = 0.0; inited = true; }
  double filter(double x){
    if(!inited){xPrev=x; dxPrev=0; inited=true;}
    double dx=(x-xPrev)/dt;
    double aD=alpha(dt,dcutoff);
    double dxHat=aD*dx+(1-aD)*dxPrev;
    double cutoff=minCutoff+beta*std::abs(dxHat);
    double a=alpha(dt,cutoff);
    double xHat=a*x+(1-a)*xPrev;
    xPrev=xHat; dxPrev=dxHat;
    return xHat;
  }
};
