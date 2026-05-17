/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "sql/executor/drop_table_executor.h"
#include "common/log/log.h"
#include "event/sql_event.h"
#include "event/session_event.h"
#include "sql/stmt/drop_table_stmt.h"
#include "storage/db/db.h"
#include "session/session.h"

RC DropTableExecutor::execute(SQLStageEvent *sql_event)
{
  DropTableStmt *stmt = static_cast<DropTableStmt *>(sql_event->stmt());
  if (nullptr == stmt) {
    LOG_WARN("stmt is null");
    return RC::INVALID_ARGUMENT;
  }

  SessionEvent *session_event = sql_event->session_event();
  if (nullptr == session_event) {
    LOG_WARN("session event is null");
    return RC::INVALID_ARGUMENT;
  }

  Db *db = session_event->session()->get_current_db();
  if (nullptr == db) {
    LOG_WARN("db is null");
    return RC::INVALID_ARGUMENT;
  }

  return db->drop_table(stmt->table_name().c_str());
}