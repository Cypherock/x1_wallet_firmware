/**
 * @file    ui_core_confirm.c
 * @author  Cypherock X1 Team
 * @brief   A ready-made confirmation UI that accepts rejection callback.
 * @copyright Copyright (c) 2023 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 *target=_blank>https://mitcc.org/</a>
 *
 ******************************************************************************
 * @attention
 *
 * (c) Copyright 2023 by HODL TECH PTE LTD
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject
 * to the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR
 * ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
 * WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 *
 * "Commons Clause" License Condition v1.0
 *
 * The Software is provided to you by the Licensor under the License,
 * as defined below, subject to the following condition.
 *
 * Without limiting other conditions in the License, the grant of
 * rights under the License will not include, and the License does not
 * grant to you, the right to Sell the Software.
 *
 * For purposes of the foregoing, "Sell" means practicing any or all
 * of the rights granted to you under the License to provide to third
 * parties, for a fee or other consideration (including without
 * limitation fees for hosting or consulting/ support services related
 * to the Software), a product or service whose value derives, entirely
 * or substantially, from the functionality of the Software. Any license
 * notice or attribution required by the License must also include
 * this Commons Clause License Condition notice.
 *
 * Software: All X1Wallet associated files.
 * License: MIT
 * Licensor: HODL TECH PTE LTD
 *
 ******************************************************************************
 */

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include "ui_core_confirm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "error.pb.h"
#include "events.h"
#include "ui_screens.h"
#include "ui_scroll_page.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

/**
 * Longest body shown on one scrollable page. A page's height is a 16-bit
 * coordinate; a body of N chars has at most N + 1 lines, so this keeps any
 * body far below the height at which the page count would wrap and offer
 * Accept before the end of the text. Longer bodies are split across pages.
 */
#define CORE_SCROLL_PAGE_CHUNK_MAX 1024

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief
 *
 * @param reject_cb
 * @return
 */
static bool wait_for_event(ui_core_rejection_cb *reject_cb);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static bool wait_for_event(ui_core_rejection_cb *reject_cb) {
  evt_status_t events = get_events(EVENT_CONFIG_UI, MAX_INACTIVITY_TIMEOUT);
  if (true == events.p0_event.flag) {
    // core will handle p0 events, exit now
    return false;
  }
  // only an explicit confirm approves; a reject or any other event does not
  volatile bool confirmed = events.ui_event.event_occured &&
                            UI_EVENT_CONFIRM == events.ui_event.event_type;
  if (!confirmed) {
    // user rejected, send error and return false
    if (NULL != reject_cb) {
      reject_cb(ERROR_COMMON_ERROR_USER_REJECTION_TAG,
                ERROR_USER_REJECTION_CONFIRMATION);
    }
    return false;
  }

  // checked again so that one skipped compare can not approve
  if (UI_EVENT_CONFIRM != events.ui_event.event_type || !confirmed) {
    return false;
  }
  return true;
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

bool core_confirmation(const char *body, ui_core_rejection_cb *reject_cb) {
  confirm_scr_init(body);
  return wait_for_event(reject_cb);
}

bool core_scroll_page(const char *title,
                      const char *body,
                      ui_core_rejection_cb *reject_cb) {
  size_t body_len = (NULL == body) ? 0 : strlen(body);
  if (body_len <= CORE_SCROLL_PAGE_CHUNK_MAX) {
    ui_scrollable_page(title, body, MENU_SCROLL_HORIZONTAL, false);
    return wait_for_event(reject_cb);
  }

  // show a long body in parts, each confirmed in turn: "<title> (i/n)"
  char *chunk = (char *)malloc(CORE_SCROLL_PAGE_CHUNK_MAX + 1);
  if (NULL == chunk) {
    if (NULL != reject_cb) {
      reject_cb(ERROR_COMMON_ERROR_UNKNOWN_ERROR_TAG, 1);
    }
    return false;
  }
  size_t chunk_count =
      (body_len + CORE_SCROLL_PAGE_CHUNK_MAX - 1) / CORE_SCROLL_PAGE_CHUNK_MAX;
  bool status = true;
  for (size_t i = 0; i < chunk_count && status; i++) {
    size_t offset = i * CORE_SCROLL_PAGE_CHUNK_MAX;
    size_t len = body_len - offset;
    if (len > CORE_SCROLL_PAGE_CHUNK_MAX) {
      len = CORE_SCROLL_PAGE_CHUNK_MAX;
    }
    memcpy(chunk, body + offset, len);
    chunk[len] = '\0';

    char part_title[64] = "";
    snprintf(part_title,
             sizeof(part_title),
             "%s (%lu/%lu)",
             (NULL == title) ? "" : title,
             (unsigned long)(i + 1),
             (unsigned long)chunk_count);
    ui_scrollable_page(part_title, chunk, MENU_SCROLL_HORIZONTAL, false);
    status = wait_for_event(reject_cb);
  }
  free(chunk);
  return status;
}

// TODO: merge with above function
bool core_scroll_non_sticky_heading_page(const char *title,
                                         const char *body,
                                         ui_core_rejection_cb *reject_cb) {
  scrollable_page_options_t options = {
      .is_heading_sticky = false,
      .are_cancel_accept_btn_visible = false,
      .page_orientation = MENU_SCROLL_HORIZONTAL};
  ui_scrollable_page_with_options(title, body, options);
  return wait_for_event(reject_cb);
}
