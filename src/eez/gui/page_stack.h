/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#pragma once

#include <stdint.h>

#include <eez/gui/transition.h>

// the max. number of pages on a stack
#ifndef CONF_GUI_PAGE_NAVIGATION_STACK_SIZE
#define CONF_GUI_PAGE_NAVIGATION_STACK_SIZE 10
#endif

namespace eez {
namespace gui {

class Page;

// an id for PageOnStack::instanceId
uint32_t getNextPageInstanceId();

struct PageOnStack {
    int pageId = EEZ_PAGE_ID_NONE;
    Page *page = nullptr;

    // Every page put on a stack has an id of its own, never 0: it tells this
    // page from another one with the same pageId, before it or after it.
    uint32_t instanceId = 0;

    // What the page is about (see AppContext::getPageContext), as it was when
    // the page was the active page last.
    int32_t context = 0;

    // how the page came in
    PageAnimation animation = PAGE_ANIMATION_NONE;

    // the timeline position the page is drawn at
    float timelinePosition = 0;
};

// Pages one above the other. An app context shows one stack at a time
// (AppContext::showStack), the pages on the other ones stay as they are until
// their stack is shown again.
class PageStack {
    friend class AppContext;

public:
    // The page the stack starts with, and its context (PageOnStack::context): it
    // is opened when the stack is shown and has no pages.
    void setRootPage(int pageId, int32_t context = 0);
    int getRootPageId() const { return m_rootPageId; }

    bool isEmpty() const { return m_numPages == 0; }
    bool isFull() const { return m_numPages == CONF_GUI_PAGE_NAVIGATION_STACK_SIZE; }
    int getNumPages() const { return m_numPages; }

    // index 0: the page at the bottom, the top page is the last one
    const PageOnStack &getPage(int index) const { return m_pages[index]; }
    // EEZ_PAGE_ID_NONE if the stack is empty
    int getTopPageId() const { return m_numPages > 0 ? m_pages[m_numPages - 1].pageId : EEZ_PAGE_ID_NONE; }

    // the index of the topmost page with the id, -1: it is not on the stack
    int findPage(int pageId) const;

private:
    PageOnStack m_pages[CONF_GUI_PAGE_NAVIGATION_STACK_SIZE];
    int m_numPages = 0;

    int m_rootPageId = EEZ_PAGE_ID_NONE;
    int32_t m_rootPageContext = 0;

    // how the stack came in when it was shown last
    PageAnimation m_animation = PAGE_ANIMATION_NONE;

    // the next stack of the app context
    PageStack *m_next = nullptr;

    void push(const PageOnStack &pageOnStack);
    // the pages above it go one down
    void remove(int index);
    PageOnStack &top() { return m_pages[m_numPages - 1]; }
};

} // namespace gui
} // namespace eez
