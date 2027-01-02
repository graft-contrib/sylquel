# sylquel

English | [简体中文](README.zh-CN.md)

Type-safe SQL for MoonBit and Graft. Shares one AST, semantic verifier, and renderer (`Postgres`, `Sqlite`, `Mysql`) across a typed query DSL (`sylquel/row`), compile-time SQL macros (`sylquel/plugin`), and a pure MoonBit core (`mbt_compat = "strict"`).

## Contents

- [Install](#install)
- [Packages](#packages)
- [Queries (`sylquel/row`)](#queries-sylquelrow)
  - [Select](#select)
  - [Joins](#joins)
  - [Grouping & Windows](#grouping--windows)
  - [DML & Params](#dml--params)
  - [Compile-Time Checks](#compile-time-checks)
- [Macros (`sylquel/plugin`)](#macros-sylquelplugin)
- [Pure MoonBit](#pure-moonbit)
- [Examples](#examples)

## Install

```bash
moon add graft-contrib/sylquel
```

## Packages

| Package | Targets | Contents |
|---|---|---|
| `graft-contrib/sylquel` | all | Re-exports `ast`, `exec`, `dynamic`, `dsl`, plus `using (db : Session)` helpers |
| `sylquel/ast` | all | SQL AST, lexer, parser, verifier, Postgres/SQLite/MySQL renderer |
| `sylquel/exec` | all | `ToSql`/`FromSql`/`FromRow`/`FromCursor`, `Query[R]`, `Executor`, `Session`, `MockExecutor` |
| `sylquel/dynamic` | all | Runtime query builders (`SelectBuilder`, `InsertBuilder`, `UpdateBuilder`, `DeleteBuilder`) |
| `sylquel/dsl` | all | Typed `Expr[T, K]` (`Scalar`/`Col`/`Agg`/`Win`), `Subquery[T, One \| Many]`, typed DML |
| `sylquel/row` | all | Zero-macro typed query DSL for Graft (joins, `GROUP BY`, CTEs, windows, DML, custom param slots) |
| `sylquel/plugin` | all | In-process `graft/vm` macros (`#@sylquel.table`, `select!`, `sql#\|`/`pg#\|`/`sqlite#\|`/`mysql#\|`) + LSP |
| `sylquel/sqlite` | native | Native SQLite driver with `SqliteCursor` |

## Queries (`sylquel/row`)

Queries are dialect-agnostic values (`RowQuery[S]`, `GroupedRowQuery[S, G]`). Schemas, join scopes, outer-join nullability, expression kinds, and cursor decoders are all resolved at compile time with zero macros.

### Select

`from[T]` reads fields directly from any record `struct` via `FromStruct[T]`. `.pick[...]` / `.drop[...]` narrow columns at compile time, and `fetch_struct_one` decodes straight back into `User`.

```gmbt
#derive(Eq, Debug)
struct User {
  id : Int64
  name : String
  email : String
  secret : String
}

let users = @row.from[User]("users", alias_="u")

let public_users = users.drop[("secret",)]()          // #(id, name, email)
let contacts     = users.pick[("name", "email")]()    // #(name, email)

let scored = users
  .filter(u => u.id.ge(1L).and_(u.name.like("a%")))
  .select(u => #(email = u.email, score = u.id.mul(2L)))
  .order_by(r => [r.score.desc()])
  .limit(10L)

let rows = scored.fetch_all(db)                       // Array[#(email : String, score : Int64)]
let ada : User = users.filter(u => u.id.eq(7L)).fetch_struct_one(db)
```

### Joins

Joined tables keep separate positional scopes (`(e, s, d) => ...`), so duplicate `id` columns never collide. `LEFT` / `RIGHT` / `FULL` joins wrap nullable sides in `Option` without double-wrapping existing `T?` columns, and `.coalesce(...)` narrows `T?` back to `T`.

```gmbt
struct Dept     { id : Int64; title : String }
struct Employee { id : Int64; name : String; dept_id : Int64; manager_id : Int64? }
struct SaleNote { id : Int64; person : Int64; amount : Int64; note : String? }

let emps  = @row.from[Employee]("employee", alias_="e")
let sales = @row.from[SaleNote]("sale", alias_="s")
let depts = @row.from[Dept]("dept", alias_="d")

let report = emps
  .inner_join(sales, (e, s) => e.id.eq(s.person))
  .left_join(depts, (e, _s, d) => e.dept_id.eq(d.id))
  .select((e, s, d) => #(
    emp_id = e.id,
    sale_id = s.id,
    dept = d.title,                                // String?
    dept_label = d.title.coalesce("unassigned"),   // String
    note = s.note,                                 // String? (stays String?, not String??)
  ))

// Self-join: e.manager_id (Int64?) == m.id (Int64)
let mgrs = @row.from[Employee]("employee", alias_="m")
let org = emps
  .left_join(mgrs, (e, m) => e.manager_id.eq(m.id))
  .select((e, m) => #(employee = e.name, manager = m.name))

// Skipping .select(...) decodes directly to a tuple of row records: (EmpRow, DeptRow)
let (e0, d0) = emps.inner_join(depts, (e, d) => e.dept_id.eq(d.id)).fetch_one(db)
```

### Grouping & Windows

Expressions track their SQL kind (`Scalar < Col < Agg < Win`) via `KindLub`. After `.group_by(...)`, non-grouped columns become `AggCol[V]`: they allow pre-aggregation math (`s.amount.add(1L).sum()`) and cannot be selected without aggregating. `.group_all()` drops the empty group key parameter.

```gmbt
let people = @row.from[Person]("person", alias_="p")
let sales  = @row.from[Sale]("sale", alias_="s")

let ranking = people
  .inner_join(sales, (p, s) => p.id.eq(s.person))
  .filter((_p, s) => s.amount.ge(5L))
  .group_by((p, _s) => #(id = p.id, name = p.name))
  .having((g, _p, _s) => @row.count_all().gt(0L).and_(g.name.is_not_null()))
  .select((g, _p, s) => #(
    customer = g.name,
    total = s.amount.add(1L).sum(),
    sales = @row.count_all(),
  ))
  .order_by(r => [r.total.desc()])
  .limit(5L)

let overall = @row.with_cte(ranking, "ranked", ranked =>
  ranked
    .group_all()
    .select(r => #(average = r.total.avg_opt(), customers = @row.count_all())),
)

let active_ranked = people
  .inner_join(sales, (p, s) => p.id.eq(s.person))
  .where_exists(sales, (p, _s, s2) => s2.person.eq(p.id).and_(s2.amount.ge(10L)))
  .select((p, s) => #(
    customer = p.name,
    tier = @row.case_().when(s.amount.ge(100L), "vip").else_("std"),
    rn = @row.row_number().over(
      partition_by=[p.id.to_ast()],
      order_by=[s.amount.desc()],
    ),
  ))
```

### DML & Params

- `from_flattened[R, Sep]` / `insert_flattened[Sep]` flatten nested named tuples into separator-joined columns.
- `update_patch[T]` derives `@row.Patch[T]` and only writes `Some(...)` fields into `SET`.
- `insert_checked_row` requires `where All[R, @exec.ToSql]`.
- `bind_params` maps a record of `SqlParamSlot` descriptors (with associated `type Value`) into typed parameter values and bound `Expr` closure arguments.

```gmbt
#derive(Eq, Debug)
pub(all) struct Dollars { amount : Int64 }
struct CentsSlot {}

impl @row.SqlParamSlot for CentsSlot {
  type Value = Dollars
  fn encode_slot(_self, d) {
    Int64(d.amount * 100L)
  }
}

impl @exec.FromCursor for Dollars with from_cursor(cur, idx) {
  { amount: cur.get_int64(idx) / 100L }
}

// Nested record -> columns `id`, `addr_city`, `addr_zip`
let contacts = @row.from_flattened[
  #(id : Int64, addr : #(city : String, zip : String)),
  "_",
]("contacts", alias_="c").filter(c => c.addr_city.eq("NYC"))

let flat_ins = @row.insert_flattened["_"](
  "contacts",
  #(id = 1L, addr = #(city = "NYC", zip = "10001")),
)

let upd = @row.update_patch[Member](
  "member",
  #(id = None, name = Some("ada")),
  m => m.id.eq(1L),
)
let ins = @row.insert_checked_row("member", #(id = 2L, name = "grace"))

let q = @row.bind_params(
  #(budget = CentsSlot::{ }, owner = @row.StringSlot::{ }),
  #(budget = Dollars::{ amount: 25L }, owner = "ada"),
  (budget_cents, owner_name) => @row.from[Member]("member", alias_="m")
    .filter(m => m.name.eq(owner_name))
    .select(m => #(name = m.name, budget = budget_cents)),
)
given _db : @exec.Session = sess
let row = @row.fetch_one_using(q)
```

### Compile-Time Checks

| Invalid SQL | Rejected by |
|---|---|
| Aggregate or window in `WHERE`, `JOIN ON`, `GROUP BY`, `EXISTS`, `UPDATE`/`DELETE WHERE` | `IsFilterable[K]` |
| Window function in `HAVING` | `IsHavingAllowed[K]` |
| Aggregate in ungrouped `.select(...)` | `NoAgg[Kind]` (`SelectRow[P]`) |
| Ungrouped column in grouped `.select(...)` | `AggCol[V]` (`GroupedSelectRow[P]`) |
| Nested aggregates (`SUM(SUM(x))`) | `IsFilterable[K]` |
| Unknown column in `.pick[...]` / `.drop[...]` | `@tuple.Pick` / `@tuple.Drop` |
| Type mismatch in comparisons or non-numeric math | `same_base_type_witness` / `SqlNum` |
| Mismatched schemas in `UNION` / `INTERSECT` / `EXCEPT` | `RowQuery[S]` |
| Non-`ToSql` column in `insert_checked_row` | `where All[R, @exec.ToSql]` |

## Macros (`sylquel/plugin`)

Importing `"graft-contrib/sylquel"` in `moon.pkg` automatically exports the `@sylquel` macro plugin. To use the plugin standalone without importing the root package, declare it in `graft.pkg`:

```text
uses {
  "graft-contrib/sylquel/plugin" @sylquel,
}
```

`select! { ... }` and neutral `sql#|` / `sql$|` are parsed, schema-checked, and pre-rendered at compile time for `Postgres`, `Sqlite`, and `Mysql`, then dispatched on `db.dialect()`. Dialect-specific tags (`pg#|`, `sqlite#|`, `mysql#|`) are available when you want raw dialect SQL.

```gmbt
#derive(Eq, Debug)
#@sylquel.table("person", pk="id")
pub(all) struct Person {
  id : Int64
  name : String
}

#derive(Eq, Debug)
#@sylquel.table("sale", pk="id")
pub(all) struct Sale {
  id : Int64
  person : Int64
  amount : Int64
}

pub const Details = select! {
  from person as p
  left_join sale as s on s.person == p.id
  select {
    customer: p.name,
    amount: s.amount,
  }
  order_by p.id asc, s.id asc
}

pub const Ranking = select! {
  from person as p
  inner_join sale as s on s.person == p.id
  select {
    customer: p.name,
    total: sum(s.amount),
    sales: count(),
  }
  where s.amount >= :minimum
  group_by p.id, p.name
  having count() > :threshold
  order_by total desc
  limit :max_rows
}

pub const Overall = select! {
  from Ranking as ranked
  select {
    average: avg(ranked.total),
    customers: count(),
  }
}
```

Generated constants provide `::all`, `::one`, `::opt`, `::query`, and `::sql(dialect~)` (or `::exec` for non-`RETURNING` DML):

```gmbt
let rows = Ranking::all(sqlite_db, minimum=500L, threshold=0L, max_rows=2L)
let stat = Overall::one(pg_session, minimum=500L, threshold=0L, max_rows=2L)
let my_sql = Ranking::sql(dialect=Mysql)
```

## Pure MoonBit

The root package and `ast` / `exec` / `dynamic` / `dsl` / `sqlite` enforce `mbt_compat = "strict"` and work directly in standard `.mbt` with zero Graft dependency:

```mbt nocheck
let id_col : @sylquel.TypedCol[Int64] = @sylquel.TypedCol::new("id")
let name_col : @sylquel.TypedCol[String] = @sylquel.TypedCol::new("name")

let ins = @sylquel.insert_into("accounts")
  .set_val(id_col, 1L)
  .set_val(name_col, "alice")
  .on_conflict_do_update(["id"], ["name"])
let affected = ins.exec(sess)

let q : @sylquel.Query[(Int64, String)] = @sylquel.Query::from_cursor(
  "SELECT id, name FROM accounts WHERE id = $1",
  [Int64(1L)],
  cur => (cur.get_int64(0), cur.get_string(1)),
)
let (id, name) = q.fetch_one(sess)

let stmt = @sylquel.parse_statement(
  "SELECT id, name FROM accounts WHERE id >= $1",
)
@sylquel.verify_statement(stmt)
let sqlite_sql = @sylquel.render_statement(stmt, Sqlite).sql
```

With Graft `given` context threading:

```gmbt
given _db : @sylquel.Session = sess
let account_id = @sylquel.run_one(
  @sylquel.Query::from_cursor(
    "SELECT id FROM accounts WHERE id = $1",
    [Int64(42L)],
    cur => cur.get_int64(0),
  ),
)
```

## Examples

- `examples/app`: `select!`, `sql$|`, `@row.drop` / `@row.update_patch`, and `using (db : @sylquel.Session)`.
- `examples/sqlite_demo`: Live SQLite demo exercising `sylquel/row`, `select!`, and `sql#|` DML:

```bash
graft run examples/sqlite_demo --target native
```
