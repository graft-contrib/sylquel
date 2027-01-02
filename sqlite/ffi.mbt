///|
/// Opaque GC-managed SQLite database connection handle.
priv type RawDb

///|
/// Opaque GC-managed SQLite prepared statement handle.
priv type RawStmt

///|
extern "c" fn sqlite_db_empty() -> RawDb = "sylquel_sqlite_db_empty"

///|
#borrow(path, out)
extern "c" fn sqlite_open_raw(path : Bytes, out : Ref[RawDb]) -> Int32 = "sylquel_sqlite_open"

///|
#borrow(db)
extern "c" fn sqlite_close_raw(db : RawDb) -> Unit = "sylquel_sqlite_close"

///|
#borrow(db, sql)
extern "c" fn sqlite_exec_raw(db : RawDb, sql : Bytes) -> Int32 = "sylquel_sqlite_exec"

///|
#borrow(db)
extern "c" fn sqlite_errmsg_raw(db : RawDb) -> Bytes = "sylquel_sqlite_errmsg"

///|
#borrow(db)
extern "c" fn sqlite_changes_raw(db : RawDb) -> Int64 = "sylquel_sqlite_changes"

///|
extern "c" fn sqlite_stmt_empty() -> RawStmt = "sylquel_sqlite_stmt_empty"

///|
#borrow(db, sql, out)
extern "c" fn sqlite_prepare_raw(
  db : RawDb,
  sql : Bytes,
  out : Ref[RawStmt],
) -> Int32 = "sylquel_sqlite_prepare"

///|
#borrow(stmt)
extern "c" fn sqlite_finalize_raw(stmt : RawStmt) -> Unit = "sylquel_sqlite_finalize"

///|
#borrow(stmt)
extern "c" fn sqlite_step_raw(stmt : RawStmt) -> Int32 = "sylquel_sqlite_step"

///|
#borrow(stmt)
extern "c" fn sqlite_bind_null_raw(stmt : RawStmt, idx : Int32) -> Int32 = "sylquel_sqlite_bind_null"

///|
#borrow(stmt)
extern "c" fn sqlite_bind_int64_raw(
  stmt : RawStmt,
  idx : Int32,
  val : Int64,
) -> Int32 = "sylquel_sqlite_bind_int64"

///|
#borrow(stmt)
extern "c" fn sqlite_bind_double_raw(
  stmt : RawStmt,
  idx : Int32,
  val : Double,
) -> Int32 = "sylquel_sqlite_bind_double"

///|
#borrow(stmt, val)
extern "c" fn sqlite_bind_text_raw(
  stmt : RawStmt,
  idx : Int32,
  val : Bytes,
) -> Int32 = "sylquel_sqlite_bind_text"

///|
#borrow(stmt, val)
extern "c" fn sqlite_bind_blob_raw(
  stmt : RawStmt,
  idx : Int32,
  val : Bytes,
) -> Int32 = "sylquel_sqlite_bind_blob"

///|
#borrow(stmt)
extern "c" fn sqlite_col_count_raw(stmt : RawStmt) -> Int32 = "sylquel_sqlite_col_count"

///|
#borrow(stmt)
extern "c" fn sqlite_col_name_raw(stmt : RawStmt, idx : Int32) -> Bytes = "sylquel_sqlite_col_name"

///|
#borrow(stmt)
extern "c" fn sqlite_col_type_raw(stmt : RawStmt, idx : Int32) -> Int32 = "sylquel_sqlite_col_type"

///|
#borrow(stmt)
extern "c" fn sqlite_col_int64_raw(stmt : RawStmt, idx : Int32) -> Int64 = "sylquel_sqlite_col_int64"

///|
#borrow(stmt)
extern "c" fn sqlite_col_double_raw(stmt : RawStmt, idx : Int32) -> Double = "sylquel_sqlite_col_double"

///|
#borrow(stmt)
extern "c" fn sqlite_col_text_raw(stmt : RawStmt, idx : Int32) -> Bytes = "sylquel_sqlite_col_text"

///|
#borrow(stmt)
extern "c" fn sqlite_col_blob_raw(stmt : RawStmt, idx : Int32) -> Bytes = "sylquel_sqlite_col_blob"
