/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

//
// Created by Wangyunlai on 2022/5/22.
//

#include "sql/stmt/update_stmt.h"
#include "sql/stmt/filter_stmt.h"
#include "common/log/log.h"
#include "storage/db/db.h"
#include "storage/table/table.h"
UpdateStmt::~UpdateStmt()
{
  delete value_;
  delete filter_;
}
UpdateStmt::UpdateStmt(Table *table, const char *attr_name, Value *value, FilterStmt *filter)
    : table_(table), attribute_name_(attr_name), value_(value), filter_(filter)
{}
StmtType UpdateStmt::type() const
{
  return StmtType::UPDATE;
}

RC UpdateStmt::create(Db *db, const UpdateSqlNode &update, Stmt *&stmt)
{
  // 1. 参数检查
  if (nullptr == db) {
    LOG_WARN("db is null");
    return RC::INVALID_ARGUMENT;
  }

  // 2. 查找表
  Table *table = db->find_table(update.relation_name.c_str());
  if (nullptr == table) {
    LOG_WARN("no such table: %s", update.relation_name.c_str());
    return RC::SCHEMA_TABLE_NOT_EXIST;
  }

  // 3. 检查更新的字段是否存在
  const TableMeta &table_meta = table->table_meta();
  const FieldMeta *field_meta = table_meta.field(update.attribute_name.c_str());
  if (nullptr == field_meta) {
    LOG_WARN("no such field: %s", update.attribute_name.c_str());
    return RC::SCHEMA_FIELD_NOT_EXIST;
  }

  // 4. 检查值的类型是否与字段类型兼容（简单校验）
  Value *value = new Value(update.value);  // 拷贝值
  if (value->attr_type() != field_meta->type()) {
    LOG_WARN("value type mismatch: field type=%d, value type=%d",
             field_meta->type(), value->attr_type());
    delete value;
    return RC::SCHEMA_FIELD_TYPE_MISMATCH;
  }

  // 5. 构建过滤条件（WHERE 子句）
  FilterStmt *filter = nullptr;
  if (!update.conditions.empty()) {
    // 注意：单表 update 中，tables 只包含当前表，我们创建一个仅含当前表的 map
    unordered_map<string, Table *> table_map;
    table_map[table->name()] = table;

    RC rc = FilterStmt::create(db, table, &table_map,
                               update.conditions.data(),
                               static_cast<int>(update.conditions.size()),
                               filter);
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to create filter statement. rc=%d", rc);
      delete value;
      return rc;
    }
  }

  // 6. 创建 UpdateStmt 对象
  stmt = new UpdateStmt(table, update.attribute_name.c_str(), value, filter);
  return RC::SUCCESS;
}