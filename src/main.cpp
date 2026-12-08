#include "dex_handler.h"
#include "dex_listener_example.h"

#include <csignal>
#include <iostream>

namespace {
dex_callbacks *g_listener = nullptr;
}

// Signal handlers must only do async-signal-safe work. Do not call stop()/join() here;
// request_stop() only sets a flag and the actual shutdown happens on the main thread in run().
void signal_handler(int signal_number)
{
   switch (signal_number)
   {
   case SIGUSR1: {
      std::cout << "SIGUSR1 Received\n";
      rakurai::dex_connector::dump_books();
   }
   break;
   case SIGINT:
   case SIGTERM:
      if (g_listener)
      {
         g_listener->request_stop();
      }
      break;
   }
}

int main()
{
   std::signal(SIGUSR1, signal_handler);
   std::signal(SIGINT, signal_handler);
   std::signal(SIGTERM, signal_handler);

   dex_callbacks dex_listener;
   g_listener = &dex_listener;
   dex_listener.config();
   dex_listener.run();
   g_listener = nullptr;
   std::cout << "The End" << std::endl;
}
