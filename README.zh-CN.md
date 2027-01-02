# sylquel

[English](README.md) | 简体中文

面向 MoonBit 与 Graft 的类型安全 SQL 库。类型化查询 DSL（`sylquel/row`）、编译期 SQL macro（`sylquel/plugin`）与纯 MoonBit 核心（`mbt_compat = "strict"`）共享同一套 AST、语义校验器与多方言渲染器（`Postgres`、`Sqlite`、`Mysql`）。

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
| `graft-contrib/sylquel` | all | 重新导出 `ast`、`exec`、`dynamic`、`dsl` 及 `using (db : Session)` 辅助函数 |
| `sylquel/ast` | all | SQL AST、lexer、parser、verifier、Postgres/SQLite/MySQL renderer |
| `sylquel/exec` | all | `ToSql`/`FromSql`/`FromRow`/`FromCursor`、`Query[R]`、`Executor`、`Session`、`MockExecutor` |
| `sylquel/dynamic` | all | 运行时查询构建器（`SelectBuilder`、`InsertBuilder`、`UpdateBuilder`、`DeleteBuilder`） |
| `sylquel/dsl` | all | 类型化 `Expr[T, K]`（`Scalar`/`Col`/`Agg`/`Win`）、`Subquery[T, One \| Many]`、类型化 DML |
| `sylquel/row` | all | 零 macro Graft 类型化查询 DSL（join、`GROUP BY`、CTE、window、DML、自定义参数槽） |
| `sylquel/plugin` | all | 进程内 `graft/vm` macro（`#@sylquel.table`、`select!`、`sql#\|`/`pg#\|`/`sqlite#\|`/`mysql#\|`）与 LSP |
| `sylquel/sqlite` | native | 原生 SQLite driver 与 `SqliteCursor` |

## Queries (`sylquel/row`)

查询是方言无关的值（`RowQuery[S]`、`GroupedRowQuery[S, G]`）。Schema、join 作用域、外连接可空性、表达式种类与 cursor 解码器全部在编译期解析，无需 macro。

### Select

`from[T]` 通过 `FromStruct[T]` 直接读取任意 record `struct` 字段。`.pick[...]` / `.drop[...]` 在编译期裁剪列，`fetch_struct_one` 直接解码回 `User`。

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

Join 后的表各自保持独立的位置作用域（`(e, s, d) => ...`），重复的 `id` 列不会冲突。`LEFT` / `RIGHT` / `FULL` join 会将可空一侧包装为 `Option`，不会对已有 `T?` 重复包装；`.coalesce(...)` 可将 `T?` 收窄回 `T`。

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
    note = s.note,                                 // String?（保持 String?，不会变成 String??）
  ))

// Self-join：e.manager_id (Int64?) == m.id (Int64)
let mgrs = @row.from[Employee]("employee", alias_="m")
let org = emps
  .left_join(mgrs, (e, m) => e.manager_id.eq(m.id))
  .select((e, m) => #(employee = e.name, manager = m.name))

// 省略 .select(...) 时直接解码为行记录元组：(EmpRow, DeptRow)
let (e0, d0) = emps.inner_join(depts, (e, d) => e.dept_id.eq(d.id)).fetch_one(db)
```

### Grouping & Windows

表达式通过 `KindLub` 追踪 SQL 种类（`Scalar < Col < Agg < Win`）。`.group_by(...)` 之后，未分组列会变为 `AggCol[V]`：允许聚合前运算（`s.amount.add(1L).sum()`），禁止未经聚合直接 select。`.group_all()` 会省去空的分组键参数。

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

- `from_flattened[R, Sep]` / `insert_flattened[Sep]` 将嵌套 NamedTuple 拍平为带分隔符的列名。
- `update_patch[T]` 派生 `@row.Patch[T]`，只将 `Some(...)` 字段写入 `SET`。
- `insert_checked_row` 约束 `where All[R, @exec.ToSql]`。
- `bind_params` 将一组 `SqlParamSlot` 描述符（带 associated type `type Value`）映射为强类型参数值与绑定后的 `Expr` 闭包参数。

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

// 嵌套记录 -> 列名 `id`、`addr_city`、`addr_zip`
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

| 非法 SQL | 拦截机制 |
|---|---|
| `WHERE`、`JOIN ON`、`GROUP BY`、`EXISTS`、`UPDATE`/`DELETE WHERE` 中的聚合或 window 函数 | `IsFilterable[K]` |
| `HAVING` 中的 window 函数 | `IsHavingAllowed[K]` |
| 未分组 `.select(...)` 中的聚合函数 | `NoAgg[Kind]`（`SelectRow[P]`） |
| 分组 `.select(...)` 中的未分组列 | `AggCol[V]`（`GroupedSelectRow[P]`） |
| 嵌套聚合（`SUM(SUM(x))`） | `IsFilterable[K]` |
| `.pick[...]` / `.drop[...]` 中不存在的列名 | `@tuple.Pick` / `@tuple.Drop` |
| 比较或非数值运算中的类型不匹配 | `same_base_type_witness` / `SqlNum` |
| `UNION` / `INTERSECT` / `EXCEPT` 的 Schema 不一致 | `RowQuery[S]` |
| `insert_checked_row` 中未实现 `ToSql` 的列 | `where All[R, @exec.ToSql]` |

## Macros (`sylquel/plugin`)

在 `moon.pkg` 中导入 `"graft-contrib/sylquel"` 会自动导出 `@sylquel` 宏插件。如需不导入根包单独启用插件，可在 `graft.pkg` 中声明：

```text
uses {
  "graft-contrib/sylquel/plugin" @sylquel,
}
```

`select! { ... }` 与方言无关的 `sql#|` / `sql$|` 会在编译期解析、校验 Schema 并预渲染为 `Postgres`、`Sqlite`、`Mysql` 三种 SQL，运行时根据 `db.dialect()` 分派。需要原生方言 SQL 时可使用 `pg#|`、`sqlite#|`、`mysql#|`。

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

生成的常量提供 `::all`、`::one`、`::opt`、`::query` 与 `::sql(dialect~)`（非 `RETURNING` DML 提供 `::exec`）：

```gmbt
let rows = Ranking::all(sqlite_db, minimum=500L, threshold=0L, max_rows=2L)
let stat = Overall::one(pg_session, minimum=500L, threshold=0L, max_rows=2L)
let my_sql = Ranking::sql(dialect=Mysql)
```

## Pure MoonBit

根包以及 `ast` / `exec` / `dynamic` / `dsl` / `sqlite` 均启用了 `mbt_compat = "strict"`，可直接在标准 `.mbt` 中使用，零 Graft 依赖：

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

配合 Graft `given` 上下文隐式传递：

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

- `examples/app`：`select!`、`sql$|`、`@row.drop` / `@row.update_patch` 与 `using (db : @sylquel.Session)`。
- `examples/sqlite_demo`：真实 SQLite 演示，覆盖 `sylquel/row`、`select!` 与 `sql#|` DML：

```bash
graft run examples/sqlite_demo --target native
```
