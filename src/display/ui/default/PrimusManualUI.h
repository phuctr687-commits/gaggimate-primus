#pragma once

#include <lvgl.h>

class Controller;

class PrimusManualUI {
  public:
    static void setLiveScaleWeight(float weightG);
    static void open(Controller *controller);
    static void close();
    static bool isOpen();
};
