#include "dex_listener_example.h"

#include "dex_utils.h"
#include "order_entry_common.h"
#include "spdlog/spdlog.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <list>
#include <rapidjson/document.h>
#include <rapidjson/istreamwrapper.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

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
      else
      {
         SPDLOG_ERROR("Unknown dex name specified. Skipping: {}", dex);
         continue;
      }

      if (dex_config.dex_name == rakurai::dex_connector::data_types::venue::phoenix)
      {
         if (!config.HasMember("symbols") || !config["symbols"].IsArray() || config["symbols"].GetArray().Empty())
         {
            SPDLOG_ERROR("Phoenix config requires a non-empty 'symbols' array. Skipping");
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
   _dex_handler->run();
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
         static_cast<int>(sec->venue), sec->fee_rate_bps, sec->min_tick, sec->min_trade_amount, sec->token_a.name,
         sec->token_b.name);
   }
}

void dex_callbacks::on_book(rakurai::dex_connector::data_types::venue venu, const std::array<uint8_t, 32> &pool_id,
                            const std::vector<rakurai::dex_connector::data_types::book_level> &bids,
                            const std::vector<rakurai::dex_connector::data_types::book_level> &asks)
{
   ++_update_count;
   SPDLOG_INFO("Book update no {} for Pool ID: {}", (_update_count), [&]() {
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

   if (_update_count % 5 == 0)  // Send an order every 5th book update
   {
      SPDLOG_INFO("Placing new order");
      _new_ord.order_def.pool_id    = pool_id;
      _new_ord.order_def.order_side = rakurai::dex_connector::order_entry::side::sell;
      _new_ord.order_def.dex        = rakurai::dex_connector::data_types::venue::orca_clmm;
      _new_ord.qty                  = 1000;  // 1000 lamports
      _new_ord.priority_fee         = 1000;  // 1000 lamports

      // _trade_sess_interface->launch_new_order(_new_ord);  // Uncomment this line to place actual order
      SPDLOG_INFO("Launched new order");
   }

   /* Phoenix Order examples
   // place_limit: pool_id, side, dex, price_usd, qty
   _new_ord.order_def.pool_id    = pool_id;
   _new_ord.order_def.order_side = rakurai::dex_connector::order_entry::side::buy;
   _new_ord.order_def.dex        = rakurai::dex_connector::data_types::venue::phoenix;
   _new_ord.priority_fee         = 1000;

   rakurai::dex_connector::order_entry::phoenix_order_fields phoenix{};
   phoenix.action    = rakurai::dex_connector::order_entry::phoenix_action::place_limit;
   phoenix.price_usd = 74.15;
   phoenix.qty       = 0.01;

   _new_ord.phoenix = phoenix;
   SPDLOG_INFO("Launching Phoenix place_limit");
   _trade_sess_interface->launch_new_order(_new_ord);
   SPDLOG_INFO("Phoenix client_id after launch: {}", _new_ord.phoenix->client_id);

   // place_market: pool_id, side, dex, qty (no price)
   _new_ord.order_def.pool_id    = pool_id;
   _new_ord.order_def.order_side = rakurai::dex_connector::order_entry::side::sell;
   _new_ord.order_def.dex        = rakurai::dex_connector::data_types::venue::phoenix;
   _new_ord.priority_fee         = 1000;

   rakurai::dex_connector::order_entry::phoenix_order_fields phoenix{};
   phoenix.action = rakurai::dex_connector::order_entry::phoenix_action::place_market;
   phoenix.qty    = 0.02;

   _new_ord.phoenix = phoenix;
   SPDLOG_INFO("Launching Phoenix place_market");
   _trade_sess_interface->launch_new_order(_new_ord);
   SPDLOG_INFO("Phoenix client_id after launch: {}", _new_ord.phoenix->client_id);

   // cancel_by_id: dex + client_id (pool/side/price/seq from connector registry)
   _new_ord.order_def.dex       = rakurai::dex_connector::data_types::venue::phoenix;
   _new_ord.priority_fee        = 1000;

   rakurai::dex_connector::order_entry::phoenix_order_fields phoenix{};
   phoenix.action    = rakurai::dex_connector::order_entry::phoenix_action::cancel_by_id;
   phoenix.client_id = 1;  // from place launch / on_order_update (seq must be assigned)

   _new_ord.phoenix = phoenix;
   SPDLOG_INFO("Launching Phoenix cancel_by_id | client_id: {}", phoenix.client_id);
   _trade_sess_interface->launch_new_order(_new_ord);

   // cancel_all_by_market: pool_id + dex (no side / qty / price / client_id)
   _new_ord.order_def.pool_id   = pool_id;
   _new_ord.order_def.dex       = rakurai::dex_connector::data_types::venue::phoenix;
   _new_ord.priority_fee        = 1000;

   rakurai::dex_connector::order_entry::phoenix_order_fields phoenix{};
   phoenix.action = rakurai::dex_connector::order_entry::phoenix_action::cancel_all_by_market;

   _new_ord.phoenix = phoenix;
   SPDLOG_INFO("Launching Phoenix cancel_all_by_market");
   _trade_sess_interface->launch_new_order(_new_ord);
    */
}

void dex_callbacks::on_order_update(rakurai::dex_connector::order_entry::order_state order_state)
{
   if (order_state.phoenix.has_value())
   {
      const auto &phoenix = *order_state.phoenix;
      SPDLOG_INFO(
         "On Phoenix order update | Venue: {}, Slot: {}, Kind: {}, pda_index: {}, Events: {}, Positions: {}, "
         "OpenOrders: {}",
         static_cast<int>(order_state.dex), phoenix.slot, static_cast<int>(phoenix.kind), phoenix.pda_index,
         phoenix.order_events.size(), phoenix.positions.size(), phoenix.open_orders.size());

      for (size_t i = 0; i < phoenix.order_events.size(); ++i)
      {
         const auto &event = phoenix.order_events[i];
         SPDLOG_INFO(
            "  OrderEvent[{}] | status: {}, market: {}, order_type: {}, size: {} (qty={}), filled: {} (qty={}), "
            "price: {} (usd={})",
            i, event.status, event.market, event.order_type, event.size, event.size_qty, event.filled_size,
            event.filled_size_qty, event.price, event.price_usd);
      }

      for (size_t i = 0; i < phoenix.positions.size(); ++i)
      {
         const auto &pos = phoenix.positions[i];
         SPDLOG_INFO(
            "  Position[{}] | symbol: {}, seq: {}, base_lots: {} (qty={}), entry_ticks: {}, entry_usd: {} (price={}), "
            "virtual_quote_lots: {}, unsettled_funding: {}, accumulated_funding: {}, tp_triggers: {}, "
            "sl_triggers: {}",
            i, pos.symbol, pos.position_sequence_number, pos.base_position_lots, pos.base_position_qty,
            pos.entry_price_ticks, pos.entry_price_usd, pos.entry_price, pos.virtual_quote_position_lots,
            pos.unsettled_funding_quote_lots, pos.accumulated_funding_quote_lots, pos.take_profit_triggers.size(),
            pos.stop_loss_triggers.size());

         for (size_t j = 0; j < pos.take_profit_triggers.size(); ++j)
         {
            const auto &trig = pos.take_profit_triggers[j];
            SPDLOG_INFO("    TPTrigger[{}] | id: {}, trigger_ticks: {}, exec_ticks: {}, side: {}, kind: {}, status: {}", j,
                        trig.trigger_id, trig.trigger_price_ticks, trig.execution_price_ticks, trig.side, trig.kind,
                        trig.status);
         }
         for (size_t j = 0; j < pos.stop_loss_triggers.size(); ++j)
         {
            const auto &trig = pos.stop_loss_triggers[j];
            SPDLOG_INFO("    SLTrigger[{}] | id: {}, trigger_ticks: {}, exec_ticks: {}, side: {}, kind: {}, status: {}", j,
                        trig.trigger_id, trig.trigger_price_ticks, trig.execution_price_ticks, trig.side, trig.kind,
                        trig.status);
         }
      }

      for (size_t i = 0; i < phoenix.open_orders.size(); ++i)
      {
         const auto &oo = phoenix.open_orders[i];
         SPDLOG_INFO(
            "  OpenOrder[{}] | client_id: {}, symbol: {}, seq: {}, side: {}, order_type: {}, price_ticks: {}, "
            "price_usd: {} (price={}), size_remaining_lots: {} (qty={}), initial_size_lots: {} (qty={}), "
            "reduce_only: {}, is_stop_loss: {}, status: {}",
            i, oo.client_id, oo.symbol, oo.order_sequence_number, oo.side, oo.order_type, oo.price_ticks, oo.price_usd,
            oo.price, oo.size_remaining_lots, oo.size_remaining, oo.initial_size_lots, oo.initial_size, oo.reduce_only,
            oo.is_stop_loss, oo.status);
      }
      return;
   }

   SPDLOG_INFO("On order update callback | Venue: {}, Client ID: {}, Txn ID: {}, Txn status: {}",
               static_cast<int>(order_state.dex), order_state.client_id, order_state.txn_id, order_state.tx_status);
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