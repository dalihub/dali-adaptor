/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 */

// EXTERNAL INCLUDES
#include <Ecore.h>
#include <Ecore_X.h>

// The test environment has no display. These stubs replace the ecore_x functions called while a window is
// created and destroyed, so that a test can create a Window and an Adaptor without one.
extern "C" {
int ecore_x_init(const char* name)
{
  return ecore_init();
}

int ecore_x_shutdown(void)
{
  return ecore_shutdown();
}

void ecore_x_sync(void)
{
}

int ecore_x_dpi_get(void)
{
  return 96;
}

Ecore_X_Screen* ecore_x_default_screen_get(void)
{
  return nullptr;
}

void ecore_x_screen_size_get(const Ecore_X_Screen* screen, int* w, int* h)
{
  *w = 100;
  *h = 100;
}

Ecore_X_Window ecore_x_window_new(Ecore_X_Window parent, int x, int y, int w, int h)
{
  return 1;
}

void ecore_x_window_free(Ecore_X_Window win)
{
}

Eina_Bool ecore_x_input_multi_select(Ecore_X_Window win)
{
  return EINA_TRUE;
}

void ecore_x_dnd_aware_set(Ecore_X_Window win, Eina_Bool on)
{
}

void ecore_x_icccm_hints_set(Ecore_X_Window win, Eina_Bool acceptsFocus, Ecore_X_Window_State_Hint initialState, Ecore_X_Pixmap iconPixmap, Ecore_X_Pixmap iconMask, Ecore_X_Window iconWindow, Ecore_X_Window windowGroup, Eina_Bool isUrgent)
{
}

void ecore_x_icccm_protocol_set(Ecore_X_Window win, Ecore_X_WM_Protocol protocol, Eina_Bool on)
{
}

void ecore_x_icccm_name_class_set(Ecore_X_Window win, const char* name, const char* className)
{
}

void ecore_x_icccm_title_set(Ecore_X_Window win, const char* title)
{
}

void ecore_x_netwm_name_set(Ecore_X_Window win, const char* name)
{
}
}
