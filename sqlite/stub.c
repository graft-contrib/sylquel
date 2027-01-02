#include <sqlite3.h>
#include <stdint.h>
#include <string.h>
#include <moonbit.h>

#include "stub_abi.h"

typedef struct {
  sqlite3 *db;
} SylquelDb;

typedef struct {
  sqlite3_stmt *stmt;
  SylquelDb *owner;
} SylquelStmt;

static void sylquel_db_finalize(void *ptr) {
  SylquelDb *h = (SylquelDb *)ptr;
  if (h->db) {
    sqlite3_close_v2(h->db);
    h->db = NULL;
  }
}

static void sylquel_stmt_finalize(void *ptr) {
  SylquelStmt *h = (SylquelStmt *)ptr;
  if (h->stmt) {
    sqlite3_finalize(h->stmt);
    h->stmt = NULL;
  }
  if (h->owner) {
    moonbit_decref(h->owner);
    h->owner = NULL;
  }
}

static moonbit_bytes_t copy_cstr_to_bytes(const char *s, int32_t len) {
  if (!s || len <= 0) {
    return moonbit_make_bytes(0, 0);
  }
  moonbit_bytes_t b = moonbit_make_bytes(len, 0);
  memcpy(b, s, (size_t)len);
  return b;
}

MOONBIT_FFI_EXPORT
void *sylquel_sqlite_db_empty(void) {
  SylquelDb *h = (SylquelDb *)moonbit_make_external_object(
    sylquel_db_finalize, sizeof(SylquelDb)
  );
  h->db = NULL;
  return h;
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_open(mbt_borrowed_bytes_t path, void **out) {
  int32_t plen = Moonbit_array_length(path);
  if (plen <= 0 || path[plen - 1] != 0) {
    return SQLITE_MISUSE;
  }
  sqlite3 *raw = NULL;
  int rc = sqlite3_open((const char *)path, &raw);
  SylquelDb *h = (SylquelDb *)moonbit_make_external_object(
    sylquel_db_finalize, sizeof(SylquelDb)
  );
  h->db = raw;
  moonbit_decref(*out);
  *out = h;
  return (int32_t)rc;
}

MOONBIT_FFI_EXPORT
void sylquel_sqlite_close(mbt_borrowed_obj_t db) {
  SylquelDb *h = (SylquelDb *)db;
  if (h && h->db) {
    sqlite3_close_v2(h->db);
    h->db = NULL;
  }
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_exec(mbt_borrowed_obj_t db, mbt_borrowed_bytes_t sql) {
  SylquelDb *h = (SylquelDb *)db;
  if (!h || !h->db) return SQLITE_MISUSE;
  int32_t slen = Moonbit_array_length(sql);
  if (slen <= 0 || sql[slen - 1] != 0) return SQLITE_MISUSE;
  return (int32_t)sqlite3_exec(h->db, (const char *)sql, NULL, NULL, NULL);
}

MOONBIT_FFI_EXPORT
moonbit_bytes_t sylquel_sqlite_errmsg(mbt_borrowed_obj_t db) {
  SylquelDb *h = (SylquelDb *)db;
  if (!h || !h->db) {
    const char *m = "database handle is closed";
    return copy_cstr_to_bytes(m, (int32_t)strlen(m));
  }
  const char *msg = sqlite3_errmsg(h->db);
  return copy_cstr_to_bytes(msg, msg ? (int32_t)strlen(msg) : 0);
}

MOONBIT_FFI_EXPORT
int64_t sylquel_sqlite_changes(mbt_borrowed_obj_t db) {
  SylquelDb *h = (SylquelDb *)db;
  if (!h || !h->db) return 0;
  return (int64_t)sqlite3_changes64(h->db);
}

MOONBIT_FFI_EXPORT
void *sylquel_sqlite_stmt_empty(void) {
  SylquelStmt *h = (SylquelStmt *)moonbit_make_external_object(
    sylquel_stmt_finalize, sizeof(SylquelStmt)
  );
  h->stmt = NULL;
  h->owner = NULL;
  return h;
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_prepare(
  mbt_borrowed_obj_t db_obj,
  mbt_borrowed_bytes_t sql,
  void **out
) {
  SylquelDb *db = (SylquelDb *)db_obj;
  if (!db || !db->db) return SQLITE_MISUSE;
  int32_t slen = Moonbit_array_length(sql);
  if (slen <= 0 || sql[slen - 1] != 0) return SQLITE_MISUSE;
  sqlite3_stmt *raw = NULL;
  int rc = sqlite3_prepare_v2(db->db, (const char *)sql, slen, &raw, NULL);
  if (rc != SQLITE_OK) {
    if (raw) sqlite3_finalize(raw);
    return (int32_t)rc;
  }
  SylquelStmt *h = (SylquelStmt *)moonbit_make_external_object(
    sylquel_stmt_finalize, sizeof(SylquelStmt)
  );
  h->stmt = raw;
  h->owner = db;
  moonbit_incref(db);
  moonbit_decref(*out);
  *out = h;
  return SQLITE_OK;
}

MOONBIT_FFI_EXPORT
void sylquel_sqlite_finalize(mbt_borrowed_obj_t stmt) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (h && h->stmt) {
    sqlite3_finalize(h->stmt);
    h->stmt = NULL;
  }
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_step(mbt_borrowed_obj_t stmt) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return SQLITE_MISUSE;
  return (int32_t)sqlite3_step(h->stmt);
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_bind_null(mbt_borrowed_obj_t stmt, int32_t idx) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return SQLITE_MISUSE;
  return (int32_t)sqlite3_bind_null(h->stmt, idx);
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_bind_int64(
  mbt_borrowed_obj_t stmt,
  int32_t idx,
  int64_t val
) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return SQLITE_MISUSE;
  return (int32_t)sqlite3_bind_int64(h->stmt, idx, val);
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_bind_double(
  mbt_borrowed_obj_t stmt,
  int32_t idx,
  double val
) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return SQLITE_MISUSE;
  return (int32_t)sqlite3_bind_double(h->stmt, idx, val);
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_bind_text(
  mbt_borrowed_obj_t stmt,
  int32_t idx,
  mbt_borrowed_bytes_t val
) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return SQLITE_MISUSE;
  int32_t len = Moonbit_array_length(val);
  return (int32_t)sqlite3_bind_text(
    h->stmt, idx, (const char *)val, len, SQLITE_TRANSIENT
  );
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_bind_blob(
  mbt_borrowed_obj_t stmt,
  int32_t idx,
  mbt_borrowed_bytes_t val
) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return SQLITE_MISUSE;
  int32_t len = Moonbit_array_length(val);
  return (int32_t)sqlite3_bind_blob(
    h->stmt, idx, (const void *)val, len, SQLITE_TRANSIENT
  );
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_col_count(mbt_borrowed_obj_t stmt) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return 0;
  return (int32_t)sqlite3_column_count(h->stmt);
}

MOONBIT_FFI_EXPORT
moonbit_bytes_t sylquel_sqlite_col_name(mbt_borrowed_obj_t stmt, int32_t idx) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return moonbit_make_bytes(0, 0);
  const char *name = sqlite3_column_name(h->stmt, idx);
  return copy_cstr_to_bytes(name, name ? (int32_t)strlen(name) : 0);
}

MOONBIT_FFI_EXPORT
int32_t sylquel_sqlite_col_type(mbt_borrowed_obj_t stmt, int32_t idx) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return SQLITE_NULL;
  return (int32_t)sqlite3_column_type(h->stmt, idx);
}

MOONBIT_FFI_EXPORT
int64_t sylquel_sqlite_col_int64(mbt_borrowed_obj_t stmt, int32_t idx) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return 0;
  return (int64_t)sqlite3_column_int64(h->stmt, idx);
}

MOONBIT_FFI_EXPORT
double sylquel_sqlite_col_double(mbt_borrowed_obj_t stmt, int32_t idx) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return 0.0;
  return sqlite3_column_double(h->stmt, idx);
}

MOONBIT_FFI_EXPORT
moonbit_bytes_t sylquel_sqlite_col_text(mbt_borrowed_obj_t stmt, int32_t idx) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return moonbit_make_bytes(0, 0);
  const unsigned char *ptr = sqlite3_column_text(h->stmt, idx);
  int32_t len = (int32_t)sqlite3_column_bytes(h->stmt, idx);
  return copy_cstr_to_bytes((const char *)ptr, len);
}

MOONBIT_FFI_EXPORT
moonbit_bytes_t sylquel_sqlite_col_blob(mbt_borrowed_obj_t stmt, int32_t idx) {
  SylquelStmt *h = (SylquelStmt *)stmt;
  if (!h || !h->stmt) return moonbit_make_bytes(0, 0);
  const void *ptr = sqlite3_column_blob(h->stmt, idx);
  int32_t len = (int32_t)sqlite3_column_bytes(h->stmt, idx);
  if (!ptr || len <= 0) {
    return moonbit_make_bytes(0, 0);
  }
  moonbit_bytes_t b = moonbit_make_bytes(len, 0);
  memcpy(b, ptr, (size_t)len);
  return b;
}
