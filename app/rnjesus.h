#ifndef RNJESUS_H
#define RNJESUS_H

#include <QtGlobal>

  #define USE_QRANDOMGENERATOR

class RNJesus {
public:
  static void seed();
  static quint64 generate(int size);
  static quint64 generate();
};

#endif // RNJESUS_H
