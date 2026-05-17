/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#pragma once

#include <string>
#include "common/sys/rc.h"
#include "sql/stmt/stmt.h"

class Db;

/**
 * @brief 删除表的语句对象
 * @ingroup Statement
 */
class DropTableStmt : public Stmt
{
public:
  DropTableStmt() = default;
  DropTableStmt(const std::string &table_name);

  virtual ~DropTableStmt() = default;

  static RC create(Db *db, const DropTableSqlNode &drop_table, Stmt *&stmt);

  StmtType type() const override { return StmtType::DROP_TABLE; }

  const std::string &table_name() const { return table_name_; }

private:
  std::string table_name_;
};