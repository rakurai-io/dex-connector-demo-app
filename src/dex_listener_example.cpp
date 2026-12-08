#include "dex_listener_example.h"

#include "dex_utils.h"
#include "order_entry_common.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <list>
#include <rapidjson/document.h>
#include <rapidjson/istreamwrapper.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <variant>
#include <vector>

namespace {

const char *side_name(rakurai::dex_connector::order_entry::side side)
{
   using S = rakurai::dex_connector::order_entry::side;
   switch (side)
   {
   case S::buy:
      return "buy";
   case S::sell:
      return "sell";
   case S::none:
      return "none";
   default:
      return "unknown";
   }
}

const char *order_type_name(rakurai::dex_connector::order_entry::order_type_t order_type)
{
   using T = rakurai::dex_connector::order_entry::order_type_t;
   switch (order_type)
   {
   case T::market:
      return "market";
   case T::limit:
      return "limit";
   default:
      return "unknown";
   }
}

const char *txn_status_name(rakurai::dex_connector::data_types::txn_status_t status)
{
   using T = rakurai::dex_connector::data_types::txn_status_t;
   switch (status)
   {
   case T::accepted:
      return "accepted";
   case T::confirmed:
      return "confirmed";
   case T::failed:
      return "failed";
   case T::pending:
      return "pending";
   default:
      return "unknown";
   }
}

// fmt/spdlog cannot print unsigned __int128 directly.
std::string u128_to_string(rakurai::dex_connector::uint128_t value)
{
   if (value == 0)
   {
      return "0";
   }
   std::string result;
   while (value > 0)
   {
      result.push_back(static_cast<char>('0' + static_cast<unsigned>(value % 10)));
      value /= 10;
   }
   std::reverse(result.begin(), result.end());
   return result;
}

}  // namespace

void dex_callbacks::config()
{
   std::ifstream             configFile("config.json");
   rapidjson::IStreamWrapper isw{configFile};

   rapidjson::Document config{};
   if (config.ParseStream(isw).HasParseError())
   {
      SPDLOG_ERROR("Error in parsing config.json");
      exit(1);
   }

   std::list<rakurai::dex_connector::configuration::dex_config> dex_config_list;
   rakurai::dex_connector::configuration::logging_config        logging_config;
   rakurai::dex_connector::configuration::session_config        session_config;
   rakurai::dex_connector::configuration::wallet                wallet_config;
   bool                                                         cluster_mode = false;

   if (config.HasMember("app_logging") == true)
   {
      logging_config.severity           = config["app_logging"]["severity"].GetString();
      logging_config.is_console_enabled = config["app_logging"]["console"].GetBool();
      logging_config.is_file_enabled    = config["app_logging"]["file"].GetBool();
      if (config["app_logging"].HasMember("queuesize"))
      {
         logging_config.queue_size = config["app_logging"]["queuesize"].GetInt();
      }

      // Setting example application logging level
      if (logging_config.severity == "trace")
      {
         spdlog::set_level(spdlog::level::trace);
      }
      else if (logging_config.severity == "debug")
      {
         spdlog::set_level(spdlog::level::debug);
      }
      else if (logging_config.severity == "info")
      {
         spdlog::set_level(spdlog::level::info);
      }
      else if (logging_config.severity == "warning")
      {
         spdlog::set_level(spdlog::level::warn);
      }
      else if (logging_config.severity == "error")
      {
         spdlog::set_level(spdlog::level::err);
      }
      else
      {
         spdlog::set_level(spdlog::level::info);
      }
   }
   else
   {
      SPDLOG_INFO("No logging information: Switching to default");
   }

   if (config.HasMember("cluster_mode"))
   {
      cluster_mode = config["cluster_mode"].GetBool();
   }

   if (cluster_mode)
   {
      rakurai::dex_connector::configuration::uri_config loc_1, loc_2;

      if (config.HasMember("md_server_uri_1") == true && config.HasMember("node_oms_uri_1") &&
          config.HasMember("md_server_uri_2") == true && config.HasMember("node_oms_uri_2"))
      {
         loc_1.md_server_uri = config["md_server_uri_1"].GetString();
         loc_1.node_oms_uri  = config["node_oms_uri_1"].GetString();
         loc_2.md_server_uri = config["md_server_uri_2"].GetString();
         loc_2.node_oms_uri  = config["node_oms_uri_2"].GetString();
         session_config.uri.push_back(loc_1);
         session_config.uri.push_back(loc_2);
      }
      else
      {
         SPDLOG_ERROR("Uri config is incomplete");
      }
   }
   else
   {
      rakurai::dex_connector::configuration::uri_config loc_1;
      if (config.HasMember("md_server_uri_1") == true && config.HasMember("node_oms_uri_1"))
      {
         loc_1.md_server_uri = config["md_server_uri_1"].GetString();
         loc_1.node_oms_uri  = config["node_oms_uri_1"].GetString();
         session_config.uri.push_back(loc_1);
      }
      else
      {
         SPDLOG_ERROR("Uri config is incomplete");
      }
   }
   // Add a default URI value

   if (config.HasMember("wallet_pub") == true)
   {
      auto wallet_str              = config["wallet_pub"].GetString();
      wallet_config.wallet_pub_key = rakurai::dex_connector::solanaAddressToBytes(wallet_str);
   }
   else
   {
   }

   if (config.HasMember("wallet_pvt") && config["wallet_pvt"].IsArray())
   {
      const auto &arr = config["wallet_pvt"];
      if (arr.Size() == 64)
      {
         for (rapidjson::SizeType i = 0; i < arr.Size(); ++i)
         {
            wallet_config.wallet_pvt_key[i] = static_cast<uint8_t>(arr[i].GetUint());
         }
      }
      else
      {
         SPDLOG_ERROR("'pvtkey' must be an array of 64 elements");
      }
   }
   else
   {
      SPDLOG_ERROR("No Wallet provided or invalid key");
   }

   if (config.HasMember("core") == true)
   {
      session_config.core = config["core"].GetUint();
      // Add a default URI value
   }

   if (config.HasMember("reconnect_retries") == true)
   {
      session_config.reconnect_retries = config["reconnect_retries"].GetUint();
   }

   if (config.HasMember("reconnect_interval_sec") == true)
   {
      session_config.reconnect_interval_sec = config["reconnect_interval_sec"].GetUint();
   }

   if (config.HasMember("tip_transfer_account") == true)
   {
      session_config.tip_transfer_account = config["tip_transfer_account"].GetString();
   }

   if (config.HasMember("rpc_endpoint") && config["rpc_endpoint"].IsString())
   {
      session_config.rpc_endpoint = config["rpc_endpoint"].GetString();
      SPDLOG_INFO("RPC endpoint: {}", session_config.rpc_endpoint);
   }
   else
   {
      SPDLOG_INFO("No rpc_endpoint in config; using default: {}", session_config.rpc_endpoint);
   }

   auto dex_configuration = config["dex"].GetArray();

   for (rapidjson::Value::ConstValueIterator dex_configuration_itr = dex_configuration.Begin();
        dex_configuration_itr != dex_configuration.End(); ++dex_configuration_itr)
   {
      rakurai::dex_connector::configuration::dex_config dex_config;

      auto        config = dex_configuration_itr->GetObject();
      std::string dex    = config["id"].GetString();

      if (dex.compare("orca_clmm") == 0)
      {
         dex_config.dex_name = rakurai::dex_connector::data_types::venue::orca_clmm;
         dex_config.pool_typ = rakurai::dex_connector::data_types::pool_type::clmm;
      }
      else if (dex.compare("orca_amm") == 0)
      {
         dex_config.dex_name = rakurai::dex_connector::data_types::venue::orca_amm;
         dex_config.pool_typ = rakurai::dex_connector::data_types::pool_type::amm;
      }
      else if (dex.compare("raydium_amm") == 0)
      {
         dex_config.dex_name = rakurai::dex_connector::data_types::venue::raydium_amm;
         dex_config.pool_typ = rakurai::dex_connector::data_types::pool_type::amm;
      }
      else if (dex.compare("raydium_cpmm") == 0)
      {
         dex_config.dex_name = rakurai::dex_connector::data_types::venue::raydium_cpmm;
         dex_config.pool_typ = rakurai::dex_connector::data_types::pool_type::cpmm;
      }
      else if (dex.compare("raydium_clmm") == 0)
      {
         dex_config.dex_name = rakurai::dex_connector::data_types::venue::raydium_clmm;
         dex_config.pool_typ = rakurai::dex_connector::data_types::pool_type::clmm;
      }
      else if (dex.compare("meteora_dlmm") == 0)
      {
         dex_config.dex_name = rakurai::dex_connector::data_types::venue::meteora_dlmm;
         dex_config.pool_typ = rakurai::dex_connector::data_types::pool_type::dlmm;
      }
      else if (dex.compare("meteora_damm") == 0)
      {
         dex_config.dex_name = rakurai::dex_connector::data_types::venue::meteora_damm;
         dex_config.pool_typ = rakurai::dex_connector::data_types::pool_type::damm;
      }
      else if (dex.compare("phoenix") == 0)
      {
         dex_config.dex_name = rakurai::dex_connector::data_types::venue::phoenix;
         dex_config.pool_typ = rakurai::dex_connector::data_types::pool_type::perp;
      }
      else if (dex.compare("pancakeswap_clmm") == 0)
      {
         dex_config.dex_name = rakurai::dex_connector::data_types::venue::pancakeswap_clmm;
         dex_config.pool_typ = rakurai::dex_connector::data_types::pool_type::clmm;
      }
      else if (dex.compare("gmtrade") == 0)
      {
         dex_config.dex_name = rakurai::dex_connector::data_types::venue::gmtrade;
         dex_config.pool_typ = rakurai::dex_connector::data_types::pool_type::perp;
      }
      else
      {
         SPDLOG_ERROR("Unknown dex name specified. Skipping: {}", dex);
         continue;
      }

      if (dex_config.dex_name == rakurai::dex_connector::data_types::venue::phoenix ||
          dex_config.dex_name == rakurai::dex_connector::data_types::venue::gmtrade)
      {
         if (!config.HasMember("symbols") || !config["symbols"].IsArray() || config["symbols"].GetArray().Empty())
         {
            SPDLOG_ERROR("{} config requires a non-empty 'symbols' array. Skipping", dex);
            continue;
         }

         for (rapidjson::Value::ConstValueIterator symbol_itr = config["symbols"].GetArray().Begin();
              symbol_itr != config["symbols"].GetArray().End(); ++symbol_itr)
         {
            if (!symbol_itr->IsString())
            {
               SPDLOG_ERROR("Phoenix symbol entry must be a string. Skipping entry");
               continue;
            }

            dex_config.interested_symbols.emplace_back(symbol_itr->GetString());
            _preferred_symbols[static_cast<uint8_t>(dex_config.dex_name)].emplace_back(symbol_itr->GetString());
         }

         if (dex_config.interested_symbols.empty())
         {
            SPDLOG_ERROR("No valid Phoenix symbols in config. Skipping venue");
            continue;
         }
      }
      else if (config.HasMember("pool_ids") && config["pool_ids"].GetArray().Empty() == false)
      {
         for (rapidjson::Value::ConstValueIterator pool_itr = config["pool_ids"].GetArray().Begin();
              pool_itr != config["pool_ids"].GetArray().End(); ++pool_itr)
         {
            auto pool_id_bytes = rakurai::dex_connector::solanaAddressToBytes(pool_itr->GetString());

            SPDLOG_DEBUG("Adding pool ID to config: {}", [&]() {
               std::ostringstream oss;
               for (unsigned char each_byte : pool_id_bytes)
               {
                  oss << std::setw(2) << std::setfill('0') << static_cast<int>(each_byte) << " ";
               }
               return oss.str();
            }());

            dex_config.interested_pools.emplace_back(pool_id_bytes);
            _preferred_pools[static_cast<uint8_t>(dex_config.dex_name)].emplace_back(pool_id_bytes);
         }
      }
      dex_config_list.push_back(dex_config);
   }

   // Print the logs

   _dex_handler = std::make_shared<rakurai::dex_connector::dex_handler>(dex_config_list, wallet_config, logging_config,
                                                                        session_config, cluster_mode, this);
   _trade_sess_interface = std::make_shared<rakurai::dex_connector::trading_session_interface>(
      std::move(_dex_handler->create_new_trading_session()));
}

void dex_callbacks::run()
{
   // Bootstrap defs/subscriptions on a side thread.
   std::thread([this]() {
      for (int attempt = 0; attempt < 100 && !_stop_requested.load(); ++attempt)
      {
         bool all_connected = true;
         for (const auto venue : _dex_handler->get_configured_venues())
         {
            if (!_dex_handler->is_venue_connected(venue))
            {
               all_connected = false;
               break;
            }
         }
         if (all_connected && !_dex_handler->get_configured_venues().empty())
         {
            break;
         }
         std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }

      if (_stop_requested.load())
      {
         return;
      }

      for (const auto venue : _dex_handler->get_configured_venues())
      {
         if (!_dex_handler->is_venue_connected(venue))
         {
            SPDLOG_ERROR("Venue {} not connected; skipping get_pool_definitions", static_cast<int>(venue));
            continue;
         }

         SPDLOG_INFO("Requesting pool definitions for venue {}", static_cast<int>(venue));
         _dex_handler->get_pool_definitions(venue);
      }
   }).detach();

   // Detached poll loop + wait for Ctrl+C. Never join worker threads from the signal handler.
   _dex_handler->run(rakurai::dex_connector::run_mode::detached);
   while (!_stop_requested.load())
   {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
   }
   SPDLOG_INFO("Stop requested — shutting down dex_handler");
   _dex_handler->stop();
}

void dex_callbacks::request_stop()
{
   // Async-signal-safe: only set a flag. Actual stop()/join happens on the main thread in run().
   _stop_requested.store(true);
}

void dex_callbacks::on_pool_definition(rakurai::dex_connector::data_types::venue                          venue,
                                       const std::vector<rakurai::dex_connector::data_types::security *> &securities)
{
   SPDLOG_TRACE("On Pool definition callback");
   SPDLOG_INFO("Received {} pool definitions for venue: {}", securities.size(), static_cast<int>(venue));
   for (const auto *sec : securities)
   {
      SPDLOG_DEBUG(
         "Pool ID: {}, Venue: {}, Fee Rate BPS: {}, Min Tick: {}, Min Trade Amount: {}, Token A: {}, Token B: {}",
         [&]() {
            std::ostringstream oss;
            for (unsigned char each_byte : sec->pool_id)
            {
               oss << std::setw(2) << std::setfill('0') << static_cast<int>(each_byte) << " ";
            }
            return oss.str();
         }(),
         static_cast<int>(sec->venue), sec->fee_rate_bps, sec->min_tick, sec->min_trade_amount, sec->token_a.name.name,
         sec->token_b.name.name);
   }

   if (!_dex_handler)
   {
      return;
   }

   if (venue == rakurai::dex_connector::data_types::venue::phoenix)
   {
      auto sym_it = _preferred_symbols.find(static_cast<uint8_t>(venue));
      if (sym_it != _preferred_symbols.end())
      {
         for (const auto &symbol : sym_it->second)
         {
            SPDLOG_INFO("Subscribing Phoenix market by symbol: {}", symbol);
            _dex_handler->add_pool(venue, symbol);
         }
      }
   }
   else if (venue == rakurai::dex_connector::data_types::venue::gmtrade)
   {
      auto sym_it = _preferred_symbols.find(static_cast<uint8_t>(venue));
      if (sym_it != _preferred_symbols.end())
      {
         for (const auto *sec : securities)
         {
            if (!sec)
            {
               continue;
            }
            // Interest is by token name (token_a / token_b).
            const bool match = std::any_of(sym_it->second.begin(), sym_it->second.end(), [&](const std::string &want) {
               return want == sec->token_a.name.name || want == sec->token_b.name.name;
            });
            if (!match)
            {
               continue;
            }
            SPDLOG_INFO("Subscribing Gmtrade market by token name | token_a: {} token_b: {} pool: {}",
                        sec->token_a.name.name, sec->token_b.name.name,
                        rakurai::dex_connector::bytes_to_base58(sec->pool_id));
            _dex_handler->add_pool(venue, sec->pool_id);
         }
      }
   }
   else
   {
      auto pref_it = _preferred_pools.find(static_cast<uint8_t>(venue));
      if (pref_it != _preferred_pools.end() && !pref_it->second.empty())
      {
         for (const auto &pool_id : pref_it->second)
         {
            bool found = false;
            for (const auto *sec : securities)
            {
               if (sec && sec->pool_id == pool_id)
               {
                  found = true;
                  break;
               }
            }
            if (found)
            {
               _dex_handler->add_pool(venue, pool_id);
            }
            else
            {
               // Still try add_pool — will warn/reject if not in cache from this batch
               _dex_handler->add_pool(venue, pool_id);
            }
         }
      }
      else
      {
         constexpr size_t kMaxAutoSub = 5;
         size_t           added       = 0;
         for (const auto *sec : securities)
         {
            if (!sec || added >= kMaxAutoSub)
            {
               break;
            }
            _dex_handler->add_pool(venue, sec->pool_id);
            ++added;
         }
      }
   }
}

void dex_callbacks::on_book(rakurai::dex_connector::data_types::venue venu, const std::array<uint8_t, 32> &pool_id,
                            const std::vector<rakurai::dex_connector::data_types::book_level> &bids,
                            const std::vector<rakurai::dex_connector::data_types::book_level> &asks)
{
   ++_update_count;
   SPDLOG_INFO("Book update no {} | Venue: {} | Pool: {}", (_update_count), static_cast<int>(venu), [&]() {
      std::ostringstream oss;
      for (unsigned char each_byte : pool_id)
      {
         oss << std::setw(2) << std::setfill('0') << static_cast<int>(each_byte) << " ";
      }
      return oss.str();
   }());

   uint count = 0;
   SPDLOG_DEBUG("Bid Book:");
   SPDLOG_DEBUG("#,Price,Size");

   for (auto each_value : bids)
   {
      SPDLOG_DEBUG("#{},{},{}", count, each_value.price, each_value.quantity);
      ++count;
   }

   count = 0;
   SPDLOG_DEBUG("Ask Book:");
   SPDLOG_DEBUG("#,Price,Size");
   for (auto each_value : asks)
   {
      SPDLOG_DEBUG("#{},{},{}", count, each_value.price, each_value.quantity);
      ++count;
   }

   if (_update_count % 100 == 0 && order_placed == false)  // Send a single order on the 100th book update
   {
      order_placed = true;

      // =====================================================================================
      // ORDER ENTRY EXAMPLES: uncomment the one you want to try.
      //
      // Client txn id
      //   Every transaction sent through _trade_sess_interface gets a client txn id. It is
      //   what uniquely identifies that individual transaction. The connector writes it back
      //   into the request you passed in (new_order::client_id, or
      //   edit_order_request::new_client_id for an edit). Every on_order_update() for that
      //   transaction carries the same value in order_state::client_id. Save it if you want
      //   to cancel or edit the order later.
      //
      // Units
      //   qty       : swap venues = lamports of the input token; Phoenix = base lots
      //   price_usd : limit price in USD (Phoenix / Gmtrade limit orders only)
      //   Gmtrade   : size is set through gmtrade->size_usd (USD notional) and
      //               gmtrade->collateral_amount (raw collateral token units). qty is unused.
      //
      // Account setup
      //   Phoenix and Gmtrade need a one-time account setup before the first order:
      //     rakurai::dex_connector::order_entry::setup_account_request setup{};
      //     setup.dex          = rakurai::dex_connector::data_types::venue::gmtrade;  // or ::phoenix
      //     setup.priority_fee = 1000;
      //     // Phoenix only: setup.trader_pda_index, setup.subaccount_index,
      //     //               setup.has_max_positions, setup.max_positions
      //     _trade_sess_interface->setup_account(setup);
      // =====================================================================================

      // -------------------------------------------------------------------------------------
      // 1) MARKET BUY / SELL on a swap venue (orca, raydium, meteora, pancakeswap)
      // -------------------------------------------------------------------------------------
      // rakurai::dex_connector::order_entry::new_order order{};
      // order.order_def.pool_id    = pool_id;
      // order.order_def.dex        = venu;
      // order.order_def.order_side = rakurai::dex_connector::order_entry::side::buy;  // or side::sell
      // order.type                 = rakurai::dex_connector::order_entry::order_type_t::market;
      // order.qty                  = 1000;  // lamports
      // order.priority_fee         = 1000;
      // order.enable_tip           = true;
      // order.tip_transfer_amount  = 1000;
      // _trade_sess_interface->launch_new_order(order);
      // _last_client_id = order.client_id;  // save the client txn id for cancel / edit
      // SPDLOG_INFO("Swap market order launched | client txn id: {}", order.client_id);

      // -------------------------------------------------------------------------------------
      // 2) MARKET BUY / SELL on Phoenix
      // -------------------------------------------------------------------------------------
      // rakurai::dex_connector::order_entry::new_order order{};
      // order.order_def.pool_id    = pool_id;
      // order.order_def.dex        = rakurai::dex_connector::data_types::venue::phoenix;
      // order.order_def.order_side = rakurai::dex_connector::order_entry::side::buy;  // or side::sell
      // order.type                 = rakurai::dex_connector::order_entry::order_type_t::market;
      // order.qty                  = 1;  // base lots
      // order.priority_fee         = 1000;
      // _trade_sess_interface->launch_new_order(order);
      // _last_client_id = order.client_id;  // save the client txn id for cancel / edit
      // SPDLOG_INFO("Phoenix market order launched | client txn id: {}", order.client_id);

      // -------------------------------------------------------------------------------------
      // 3) MARKET BUY / SELL on Gmtrade
      // -------------------------------------------------------------------------------------
      // rakurai::dex_connector::order_entry::new_order order{};
      // order.order_def.pool_id          = pool_id;
      // order.order_def.dex              = rakurai::dex_connector::data_types::venue::gmtrade;
      // order.order_def.order_side       = rakurai::dex_connector::order_entry::side::buy;  // or side::sell
      // order.type                       = rakurai::dex_connector::order_entry::order_type_t::market;
      // order.priority_fee               = 1000;
      // order.gmtrade                    = rakurai::dex_connector::order_entry::gmtrade_order_fields{};
      // order.gmtrade->size_usd          = 11.0;
      // order.gmtrade->collateral_amount = 1100000;
      // _trade_sess_interface->launch_new_order(order);
      // _last_client_id = order.client_id;  // save the client txn id for cancel / edit
      // SPDLOG_INFO("Gmtrade market order launched | client txn id: {}", order.client_id);

      // -------------------------------------------------------------------------------------
      // 4) LIMIT BUY / SELL on Phoenix
      // -------------------------------------------------------------------------------------
      // rakurai::dex_connector::order_entry::new_order order{};
      // order.order_def.pool_id    = pool_id;
      // order.order_def.dex        = rakurai::dex_connector::data_types::venue::phoenix;
      // order.order_def.order_side = rakurai::dex_connector::order_entry::side::buy;  // or side::sell
      // order.type                 = rakurai::dex_connector::order_entry::order_type_t::limit;
      // order.price_usd            = 116.1;  // limit price in USD
      // order.qty                  = 1;      // base lots
      // order.priority_fee         = 1000;
      // _trade_sess_interface->launch_new_order(order);
      // _last_client_id = order.client_id;  // save the client txn id for cancel / edit
      // SPDLOG_INFO("Phoenix limit order launched | client txn id: {}", order.client_id);

      // -------------------------------------------------------------------------------------
      // 5) LIMIT BUY / SELL on Gmtrade
      // -------------------------------------------------------------------------------------
      // rakurai::dex_connector::order_entry::new_order order{};
      // order.order_def.pool_id          = pool_id;
      // order.order_def.dex              = rakurai::dex_connector::data_types::venue::gmtrade;
      // order.order_def.order_side       = rakurai::dex_connector::order_entry::side::buy;  // or side::sell
      // order.type                       = rakurai::dex_connector::order_entry::order_type_t::limit;
      // order.price_usd                  = 116.1;  // limit price in USD
      // order.priority_fee               = 1000;
      // order.gmtrade                    = rakurai::dex_connector::order_entry::gmtrade_order_fields{};
      // order.gmtrade->size_usd          = 11.0;
      // order.gmtrade->collateral_amount = 1100000;
      // _trade_sess_interface->launch_new_order(order);
      // _last_client_id = order.client_id;  // save the client txn id for cancel / edit
      // SPDLOG_INFO("Gmtrade limit order launched | client txn id: {}", order.client_id);

      // -------------------------------------------------------------------------------------
      // 6) CANCEL a resting limit order (Phoenix / Gmtrade)
      //    client_id is the client txn id of the order to cancel, i.e. order.client_id saved
      //    from launch_new_order() above (or edit.new_client_id if the order was edited).
      //    Send it on a later book update, once the limit order is open.
      // -------------------------------------------------------------------------------------
      // rakurai::dex_connector::order_entry::cancel_order_request cancel{};
      // cancel.dex          = rakurai::dex_connector::data_types::venue::phoenix;  // or ::gmtrade
      // cancel.client_id    = _last_client_id;
      // cancel.priority_fee = 1000;
      // _trade_sess_interface->cancel_order(cancel);

      // -------------------------------------------------------------------------------------
      // 7) EDIT a resting limit order (PHOENIX ONLY)
      //    An edit is a cancel + replace. The order identified by edit.client_id is cancelled
      //    and a new limit order is placed with the updated price / qty.
      //
      //    NOTE: editing changes the client txn id. The replacement order is a new transaction,
      //    so it gets a NEW client txn id, which is written to edit.new_client_id. From then on:
      //      - on_order_update() for the replacement order reports
      //        order_state.client_id == edit.new_client_id
      //      - any further cancel / edit of this order must use edit.new_client_id
      //      - the old client_id refers to the cancelled original order only
      //
      //    price_usd == 0 keeps the current price and qty == 0 keeps the current qty.
      //    Set at least one of them.
      // -------------------------------------------------------------------------------------
      // rakurai::dex_connector::order_entry::edit_order_request edit{};
      // edit.dex          = rakurai::dex_connector::data_types::venue::phoenix;
      // edit.client_id    = _last_client_id;  // client txn id of the order to edit
      // edit.price_usd    = 115.5;            // new limit price (0 = keep current)
      // edit.qty          = 0;                // new qty in base lots (0 = keep current)
      // edit.priority_fee = 1000;
      // _trade_sess_interface->edit_order(edit);
      // _last_client_id = edit.new_client_id;  // track the order by its new client txn id
      // SPDLOG_INFO("Phoenix edit launched | old client txn id: {}, new client txn id: {}", edit.client_id,
      //             edit.new_client_id);
   }
}

void dex_callbacks::on_order_update(rakurai::dex_connector::order_entry::order_state order_state)
{
   namespace oe = rakurai::dex_connector::order_entry;

   // order_status is only set for Phoenix / Gmtrade order events (open, fill, cancel) received
   // from market data. Price and size are raw protocol units. For transaction-only updates
   // (e.g. swaps, or a txn accepted / confirmed / failed) it is empty.
   std::string order_status = "none";
   if (order_state.order_status.has_value())
   {
      const auto &event = order_state.order_status->event;
      if (const auto *open = std::get_if<oe::order_open>(&event))
      {
         order_status = fmt::format("order_open [Symbol: {}, Side: {}, Type: {}, Price: {}, Size: {}]", open->symbol.name,
                                    side_name(open->order_side), order_type_name(open->type), u128_to_string(open->price),
                                    u128_to_string(open->size));
      }
      else if (const auto *fill = std::get_if<oe::order_fill>(&event))
      {
         // filled_size is always 0 for Gmtrade (not available on the wire)
         order_status = fmt::format("order_fill [Symbol: {}, Side: {}, Type: {}, Price: {}, Size: {}, Filled size: {}]",
                                    fill->symbol.name, side_name(fill->order_side), order_type_name(fill->type),
                                    u128_to_string(fill->price), u128_to_string(fill->size), fill->filled_size);
      }
      else if (std::holds_alternative<oe::order_cancel>(event))
      {
         order_status = "order_cancel";
      }
   }

   // client_id is the client txn id: it uniquely identifies the transaction that was sent
   // (see new_order::client_id / edit_order_request::new_client_id).
   SPDLOG_INFO(
      "On order update | Venue: {}, Client txn ID: {}, Txn ID: {}, Txn status: {}, Is pass: {}, "
      "Recv slot: {}, Confirm slot: {}, Recv time ns: {}, Confirm time ns: {}, Order status: {}",
      static_cast<int>(order_state.dex), order_state.client_id, order_state.txn_id, txn_status_name(order_state.tx_status),
      order_state.is_pass, order_state.recv_slot, order_state.confirm_slot, u128_to_string(order_state.recv_time_ns),
      u128_to_string(order_state.confirm_time_ns), order_status);
}

void dex_callbacks::on_position_update(const rakurai::dex_connector::order_entry::position_update &update)
{
   // Position updates for Phoenix / Gmtrade. A close only carries venue, kind and symbol;
   // an open also carries side, size and price (raw protocol units).
   if (update.kind == rakurai::dex_connector::order_entry::position_update_kind::open)
   {
      SPDLOG_INFO("On position update | Venue: {}, Kind: open, Symbol: {}, Side: {}, Size: {}, Price: {}",
                  static_cast<int>(update.venue), update.symbol.name, side_name(update.order_side),
                  u128_to_string(update.size), u128_to_string(update.price));
   }
   else
   {
      SPDLOG_INFO("On position update | Venue: {}, Kind: close, Symbol: {}", static_cast<int>(update.venue),
                  update.symbol.name);
   }
}

void dex_callbacks::on_ata_verification_status(const std::array<uint8_t, 32> &token_id, const std::string &ata_address,
                                               rakurai::dex_connector::ata_status status)
{
   SPDLOG_INFO(
      "On ATA verification | Token ID: {}, ATA address: {}, ATA status: {}",
      [&]() {
         std::ostringstream oss;
         for (unsigned char each_byte : token_id)
         {
            oss << std::setw(2) << std::setfill('0') << static_cast<int>(each_byte) << " ";
         }
         return oss.str();
      }(),
      ata_address, static_cast<int>(status));
}

void dex_callbacks::on_disconnection(const rakurai::dex_connector::disconnected_session &sess)
{
   SPDLOG_INFO("On disconnection | Type: {}", static_cast<int>(sess.sess_type));
}

void dex_callbacks::on_funding_rate_update(const rakurai::dex_connector::order_entry::funding_rate_update &update)
{
   if (update.update_venue == rakurai::dex_connector::data_types::venue::phoenix)
   {
      SPDLOG_INFO("Funding rate update | Phoenix symbol: {}, Rate %: {}", update.symbol.name,
                  update.funding_rate_in_percentage);
   }
   else
   {
      SPDLOG_INFO("Funding rate update | Gmtrade symbol: {}, long %: {}, short %: {}", update.symbol.name,
                  update.long_funding_rate_in_percentage, update.short_funding_rate_in_percentage);
   }
}