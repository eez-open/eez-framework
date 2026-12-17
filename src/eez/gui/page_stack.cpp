/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <eez/conf-internal.h>

#if EEZ_OPTION_GUI

#include <assert.h>

#include <eez/gui/gui.h>
#include <eez/gui/page_stack.h>

namespace eez {
namespace gui {

uint32_t getNextPageInstanceId() {
    static uint32_t lastInstanceId;
    if (++lastInstanceId == 0) {
        lastInstanceId = 1;
    }
    return lastInstanceId;
}

void PageStack::setRootPage(int pageId, int32_t context) {
    m_rootPageId = pageId;
    m_rootPageContext = context;
}

int PageStack::findPage(int pageId) const {
    for (int i = m_numPages - 1; i >= 0; i--) {
        if (m_pages[i].pageId == pageId) {
            return i;
        }
    }
    return -1;
}

void PageStack::push(const PageOnStack &pageOnStack) {
    assert(!isFull());
    m_pages[m_numPages++] = pageOnStack;
}

void PageStack::remove(int index) {
    assert(index >= 0 && index < m_numPages);
    for (int i = index + 1; i < m_numPages; i++) {
        m_pages[i - 1] = m_pages[i];
    }
    m_numPages--;
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
