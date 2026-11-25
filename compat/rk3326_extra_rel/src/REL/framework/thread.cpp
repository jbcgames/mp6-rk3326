#include "REL/framework/thread.h"

unsigned char threadStackDebugEnabled = 0;

void initializeThreadStack(unsigned long *, unsigned long) {}
int checkThreadStack(unsigned long *, int) { return 0; }

CThread::CThread(void *(*)(void *), void *, unsigned long, OSPriority, unsigned short)
    : storage(0) {}

CThread::CThread(void *(*)(void *), void *, void *, unsigned long, OSPriority, unsigned short)
    : storage(0) {}

CThread::~CThread() {}

void CThread::initialize(void *(*)(void *), void *, unsigned long *, unsigned long,
                         OSPriority, unsigned short) {}

unsigned long CThread::stackUsage() { return 0; }
