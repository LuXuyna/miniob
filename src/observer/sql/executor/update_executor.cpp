/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "sql/executor/update_executor.h"
#include "common/log/log.h"
#include "event/sql_event.h"
#include "event/session_event.h"
#include "sql/stmt/update_stmt.h"
#include "sql/stmt/filter_stmt.h"
#include "storage/db/db.h"
#include "storage/table/table.h"
#include "storage/record/record.h"
#include "storage/record/record_scanner.h"
#include "storage/trx/trx.h"
#include "common/sys/rc.h"
#include "session/session.h"

RC UpdateExecutor::execute(SQLStageEvent *sql_event)
{
  RC rc = RC::SUCCESS;

  UpdateStmt *stmt = static_cast<UpdateStmt *>(sql_event->stmt());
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

  // 1. 获取表
  Table *table = stmt->table();
  if (nullptr == table) {
    LOG_WARN("table is null");
    return RC::INVALID_ARGUMENT;
  }

  // 2. 获取字段元数据
  const TableMeta &table_meta = table->table_meta();
  const char *field_name = stmt->attribute_name();
  const FieldMeta *field_meta = table_meta.field(field_name);
  if (nullptr == field_meta) {
    LOG_WARN("field not exist: %s", field_name);
    return RC::SCHEMA_FIELD_NOT_EXIST;
  }

  // 3. 新值
  Value *new_value = stmt->value();

  // 4. 获取事务（从 Session 获取，若无则用默认）
  Trx *trx = session_event->session()->current_trx();

  // 5. 获取记录扫描器（抽象类，必须用指针）
  RecordScanner *scanner = nullptr;
  rc = table->get_record_scanner(scanner, trx, ReadWriteMode::READ_WRITE);
  if (rc != RC::SUCCESS || scanner == nullptr) {
    LOG_WARN("failed to get record scanner. rc=%d", rc);
    return rc;
  }

  rc = scanner->open_scan();
  if (rc != RC::SUCCESS) {
    LOG_WARN("failed to open scan. rc=%d", rc);
    delete scanner;
    return rc;
  }

  Record old_record;
  while ((rc = scanner->next(old_record)) == RC::SUCCESS) {
    // 检查 WHERE 条件（通过 FilterStmt 创建 ConditionFilter）
    if (stmt->filter() != nullptr) {
      // 使用 FilterStmt 的 filter_units 逐个评估
      // 注意：这里需要一个 ConditionFilter，我们简化处理：
      // 对每个 FilterUnit，比较左右值
      bool match = true;
      for (FilterUnit *unit : stmt->filter()->filter_units()) {
        // 获取左值
        Value left_value;
        if (unit->left().is_attr) {
          // 从记录中读取字段值
          const FieldMeta *left_field = unit->left().field.meta();
          int offset = left_field->offset();
          switch (left_field->type()) {
            case AttrType::INTS: {
              int val = *(int *)(old_record.data() + offset);
              left_value.set_int(val);
              break;
            }
            case AttrType::FLOATS: {
              float val = *(float *)(old_record.data() + offset);
              left_value.set_float(val);
              break;
            }
            case AttrType::CHARS: {
              const char *str = old_record.data() + offset;
              left_value.set_string(str);
              break;
            }
            default:
              match = false;
              break;
          }
        } else {
          left_value = unit->left().value;
        }

        // 获取右值
        Value right_value;
        if (unit->right().is_attr) {
          const FieldMeta *right_field = unit->right().field.meta();
          int offset = right_field->offset();
          switch (right_field->type()) {
            case AttrType::INTS: {
              int val = *(int *)(old_record.data() + offset);
              right_value.set_int(val);
              break;
            }
            case AttrType::FLOATS: {
              float val = *(float *)(old_record.data() + offset);
              right_value.set_float(val);
              break;
            }
            case AttrType::CHARS: {
              const char *str = old_record.data() + offset;
              right_value.set_string(str);
              break;
            }
            default:
              match = false;
              break;
          }
        } else {
          right_value = unit->right().value;
        }

        // 比较
        int cmp = left_value.compare(right_value);
        switch (unit->comp()) {
          case EQUAL_TO:
            match = (cmp == 0);
            break;
          case LESS_EQUAL:
            match = (cmp <= 0);
            break;
          case NOT_EQUAL:
            match = (cmp != 0);
            break;
          case LESS_THAN:
            match = (cmp < 0);
            break;
          case GREAT_EQUAL:
            match = (cmp >= 0);
            break;
          case GREAT_THAN:
            match = (cmp > 0);
            break;
          default:
            match = false;
            break;
        }

        if (!match) break;  // AND 语义：一个不匹配就跳过
      }

      if (!match) continue;
    }

    // 复制旧记录数据并修改目标字段
    int record_len = old_record.len();
    char *new_data = (char *)malloc(record_len);
    if (nullptr == new_data) {
      LOG_WARN("malloc failed");
      scanner->close_scan();
      delete scanner;
      return RC::NOMEM;   // 内存不足
}
    memcpy(new_data, old_record.data(), record_len);

    int offset = field_meta->offset();
    switch (field_meta->type()) {
      case AttrType::INTS: {
        *(int *)(new_data + offset) = new_value->get_int();
      } break;
      case AttrType::FLOATS: {
        *(float *)(new_data + offset) = new_value->get_float();
      } break;
      case AttrType::CHARS: {
        const char *str = new_value->get_string().c_str();
        strncpy(new_data + offset, str, field_meta->len());
        if (field_meta->len() > 0) {
          new_data[offset + field_meta->len() - 1] = '\0';
        }
      } break;
      default:
        LOG_WARN("unsupported field type: %d", field_meta->type());
        free(new_data);
        scanner->close_scan();
        delete scanner;
        return RC::INTERNAL;
    }

    // 删除旧记录（直接传记录对象）
    rc = table->delete_record(old_record);
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to delete old record. rc=%d", rc);
      free(new_data);
      scanner->close_scan();
      delete scanner;
      return rc;
    }

    // 插入新记录（所有权转移）
    Record new_record;
    new_record.set_data_owner(new_data, record_len);
    rc = table->insert_record(new_record);
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to insert new record. rc=%d", rc);
      
      scanner->close_scan();
      delete scanner;
      return rc;
    }
  }

  if (rc != RC::RECORD_EOF) {
    LOG_WARN("record scan error. rc=%d", rc);
    scanner->close_scan();
    delete scanner;
    return rc;
  }

  scanner->close_scan();
  delete scanner;
  return RC::SUCCESS;
}