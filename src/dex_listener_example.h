#ifndef DEX_LISTENER_EXAMPLE_H
#define DEX_LISTENER_EXAMPLE_H

#include "dex_handler.h"
#include "dex_listener.h"
#include "order_entry_common.h"

#include <atomic>
#include <map>
#include <memory>

class dex_callbacks : public rakurai::dex_connector::dex_listener
{
 public:
   void on_pool_definition(rakurai::dex_connector::data_types::venue                          venue,
                           const std::vector<rakurai::dex_connector::data_types::security *> &securities) override;
   void on_order_update(rakurai::dex_connector::order_entry::order_state order_state) override;
   void on_position_update(const rakurai::dex_connector::order_entry::position_update &update) override;
   void on_book(rakurai::dex_connector::data_types::venue venu, const std::array<uint8_t, 32> &pool_id,
                const std::vector<rakurai::dex_connector::data_types::book_level> &bids,
                const std::vector<rakurai::dex_connector::data_types::book_level> &asks) override;
   void on_ata_verification_status(const std::array<uint8_t, 32> &token_id, const std::string &ata_address,
                                   rakurai::dex_connector::ata_status status) override;
   void on_disconnection(const rakurai::dex_connector::disconnected_session &sess) override;
   void on_funding_rate_update(const rakurai::dex_connector::order_entry::funding_rate_update &update) override;
   void config();
   void run();
   void request_stop();

 private:
   std::shared_ptr<rakurai::dex_connector::dex_handler>               _dex_handler;
   std::shared_ptr<rakurai::dex_connector::trading_session_interface> _trade_sess_interface;
   std::atomic<bool>                                                  _stop_requested{false};
   std::map<uint8_t, std::vector<std::array<uint8_t, 32>>>            _preferred_pools;
   std::map<uint8_t, std::vector<std::string>>                        _preferred_symbols;
   uint                                                               _update_count = 0;
   bool                                                               order_placed  = false;
   uint64_t _last_client_id                                                         = 0;  // client txn id of last order sent
};

#endif