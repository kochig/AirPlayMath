#pragma once
#include <gst/gst.h>
#ifdef __cplusplus
extern "C" {
#endif
void math_attach(GstElement *pipeline);
void math_begin(GstElement *pipeline);
void math_input(GstElement *pipeline, GstClockTime pts, GstClockTime local_time);
void math_detach(GstElement *pipeline);
#ifdef __cplusplus
}
#endif
