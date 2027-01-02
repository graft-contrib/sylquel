# sylquel/row

Zero-macro typed SQL query DSL for Graft. Schemas, join scopes, outer-join nullability, SQL expression kinds, and cursor decoders are resolved at compile time.

## Contents

- [Select](#select)
- [Joins](#joins)
- [Grouping & Windows](#grouping--windows)
- [DML & Params](#dml--params)

## Select

```gmbt
#derive(Eq, Debug)
pub(all) struct User {
  id : Int64
  name : String
  email : String
  secret : String
}

let users = @row.from[User]("users", alias_="u")
let public_users = users.drop[("secret",)]()        // #(id, name, email)
let contacts = users.pick[("name", "email")]()      // #(name, email)

let scored = users
  .filter(u => u.id.ge(1L).and_(u.name.like("a%")))
  .select(u => #(email = u.email, score = u.id.mul(2L)))
  .order_by(r => [r.score.desc()])
  .limit(10L)

let rows = scored.fetch_all(db)                     // Array[#(email : String, score : Int64)]
let ada : User = users.filter(u => u.id.eq(7L)).fetch_struct_one(db)
```

## Joins

```gmbt
pub(all) struct Dept { id : Int64; title : String }
pub(all) struct Employee { id : Int64; name : String; dept_id : Int64; manager_id : Int64? }
pub(all) struct SaleNote { id : Int64; person : Int64; amount : Int64; note : String? }

let emps = @row.from[Employee]("employee", alias_="e")
let sales = @row.from[SaleNote]("sale", alias_="s")
let depts = @row.from[Dept]("dept", alias_="d")

let report = emps
  .inner_join(sales, (e, s) => e.id.eq(s.person))
  .left_join(depts, (e, _s, d) => e.dept_id.eq(d.id))
  .select((e, s, d) => #(
    emp_id = e.id,
    sale_id = s.id,
    dept = d.title,                                 // String?
    dept_label = d.title.coalesce("unassigned"),    // String
    note = s.note,                                  // String?
  ))

// Without .select(...), fetch_one decodes directly into (EmpRow, DeptRow)
let (e0, d0) = emps.inner_join(depts, (e, d) => e.dept_id.eq(d.id)).fetch_one(db)
```

## Grouping & Windows

```gmbt
let people = @row.from[Person]("person", alias_="p")
let sales = @row.from[Sale]("sale", alias_="s")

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

## DML & Params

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

let contacts = @row.from_flattened[
  #(id : Int64, addr : #(city : String, zip : String)),
  "_",
]("contacts", alias_="c").filter(c => c.addr_city.eq("NYC"))

let upd = @row.update_patch[Member](
  "member",
  #(id = None, name = Some("ada")),
  m => m.id.eq(1L),
)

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
