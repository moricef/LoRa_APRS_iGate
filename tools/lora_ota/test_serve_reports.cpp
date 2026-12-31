#include "serve_reports.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace labota;
    ServeReports reports;
    ServeEngine session;
    session.state=ServeEngine::SENDING;
    session.position=4096;
    assert(!reports.page(session,70000));
    reports.begin(true,0,4096);
    assert(!reports.page(session,61000)); // resumed, nothing new yet
    session.position=8192;
    session.attempt=1;
    assert(!reports.page(session,62000)); // repair
    session.attempt=0;session.nextIndex=2;
    assert(!reports.page(session,63000)); // mid-burst
    session.nextIndex=0;session.waiting=true;
    assert(!reports.page(session,64000));
    session.waiting=false;
    assert(reports.page(session,65000));
    assert(!reports.page(session,126000)); // no new page
    reports.begin(true,UINT32_MAX-999,0);
    session.position=4096;
    assert(!reports.page(session,58999));
    session.position=8192;
    assert(reports.page(session,59000)); // millis wrap, 60s elapsed
    session.state=ServeEngine::FINISHING;
    session.position=12288;
    assert(!reports.page(session,120000));
    assert(reports.terminalDue(120000));
    reports.sentFinal(122000);
    assert(!reports.terminalDue(123499));
    assert(reports.terminalDue(123500));
    reports.sentFinal(125000);
    assert(!reports.terminalDue(130000));
    reports.begin(false,130000,0);
    assert(!reports.terminalDue(230000));
    // A final report that did not leave is sent again, and not counted.
    reports.begin(true,0,0);
    reports.sentFinal(1000,false);
    assert(!reports.terminalDue(1499) && reports.terminalDue(1500));
    reports.sentFinal(1500,false);reports.sentFinal(4000,true);
    assert(!reports.terminalDue(5499) && reports.terminalDue(5500));
    reports.sentFinal(8000,true);
    assert(!reports.terminalDue(60000));
    reports.begin(true,0,0);
    reports.sentFinal(1000,false);reports.sentFinal(46000,false); // given up
    assert(!reports.terminalDue(90000));
    puts("serve reports: OK");
}
