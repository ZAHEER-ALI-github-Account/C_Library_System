// The page only draws things and passes clicks along. Every rule (loan limits,
// fines, search, validation, the file format) lives in the C code, src/library.c.

const STORAGE_KEY = "library-data";
const $ = (id) => document.getElementById(id);

/* ---------- talking to C ---------- */

const { instance } = await WebAssembly.instantiate(
  await (await fetch("library.wasm")).arrayBuffer());
const c = instance.exports;
c._initialize();

function readText(address) {
  const bytes = new Uint8Array(c.memory.buffer);
  return new TextDecoder().decode(bytes.subarray(address, bytes.indexOf(0, address)));
}

// Calls a C function. Strings are copied into C memory and freed afterwards.
function call(name, ...args) {
  const borrowed = [];
  const values = args.map((arg) => {
    if (typeof arg !== "string") return arg;
    const bytes = new TextEncoder().encode(arg.replaceAll("\0", ""));
    const address = c.api_alloc(bytes.length + 1);
    if (!address) throw new Error("Out of memory.");
    new Uint8Array(c.memory.buffer, address, bytes.length + 1).set([...bytes, 0]);
    borrowed.push(address);
    return address;
  });
  const result = c[name](...values);
  borrowed.forEach((address) => c.api_free(address));
  return result;
}

// For functions that return text we own.
function callText(name, ...args) {
  const address = call(name, ...args);
  if (!address) throw new Error("Out of memory.");
  const text = readText(address);
  c.api_free(address);
  return text;
}

// For functions that return a negative number when something is wrong.
function attempt(name, ...args) {
  const result = call(name, ...args);
  if (result < 0) throw new Error(readText(c.api_error(result)));
  return result;
}

function today() {
  const d = new Date();
  return Date.UTC(d.getFullYear(), d.getMonth(), d.getDate()) / 86400000;
}

/* ---------- saving ---------- */

let storageWorks = true;

function save() {
  try {
    localStorage.setItem(STORAGE_KEY, callText("api_save"));
    storageWorks = true;
  } catch {
    storageWorks = false;
  }
}

function start() {
  let saved = null;
  try { saved = localStorage.getItem(STORAGE_KEY); } catch { storageWorks = false; }
  if (saved === null) {
    attempt("api_samples", today());
    return;
  }
  try {
    attempt("api_load", saved);
  } catch {
    // Keep the unreadable copy rather than losing it on the next save.
    try { localStorage.setItem(`${STORAGE_KEY}-unreadable`, saved); } catch { /* full */ }
    toast("The saved data could not be read, so the library is empty.");
  }
}

/* ---------- drawing ---------- */

let view = "books", query = "", showReturned = false, data;

// Builds an element. Text is always set as text, never as HTML.
function el(tag, props = {}, ...children) {
  const node = document.createElement(tag);
  for (const [key, value] of Object.entries(props)) {
    if (key === "data") Object.assign(node.dataset, value);
    else if (key.includes("-")) node.setAttribute(key, value);
    else node[key] = value;
  }
  node.append(...children);
  return node;
}

const button = (text, onclick, label) =>
  el("button", { type: "button", onclick, ...(label && { "aria-label": label }) }, text);

const money = (n) => `Rs ${n.toLocaleString("en")}`;
const showDate = (iso) => new Date(`${iso}T00:00Z`).toLocaleDateString("en-GB",
  { day: "numeric", month: "short", year: "numeric", timeZone: "UTC" });

const CLOTH = ["#8c2f39", "#2b4570", "#8a5c12", "#47693a", "#5b3a5e", "#3f5661", "#7b3f22"];

function drawShelf() {
  const categories = [...new Set(data.books.map((b) => b.category))];
  $("shelf").replaceChildren(...data.books.map((b) => {
    const out = b.available === 0;
    const spine = el("button", {
      type: "button", title: b.title,
      className: `spine${out ? " out" : ""}${b.match ? "" : " dim"}`,
      "aria-label": out ? `${b.title}, all copies on loan` : `Issue ${b.title}, ${b.available} available`,
      "aria-disabled": String(out),
      onclick: () => !out && issueDialog(b.id),
    }, el("span", { className: "name" }, b.title), el("span", { className: "count" }, String(b.available)));
    spine.style.background = CLOTH[categories.indexOf(b.category) % CLOTH.length];
    spine.style.height = `${184 + (b.id * 37) % 41}px`;
    spine.style.width = `${40 + (b.title.length * 7) % 19}px`;
    return spine;
  }));
  if (!data.books.length) $("shelf").append(el("p", { className: "empty" }, "The shelf is empty. Add your first book."));
}

function table(headings, rows, emptyText) {
  if (!rows.length) return el("p", { className: "empty" }, emptyText);
  return el("table", {},
    el("thead", {}, el("tr", {}, ...headings.map((h) => el("th", { scope: "col" }, h)))),
    el("tbody", {}, ...rows));
}

const cell = (label, content, className = "") =>
  el("td", { className, data: label ? { label } : {} }, content);
const actions = (...buttons) => el("td", {}, el("div", { className: "actions" }, ...buttons));

function titled(main, sub) {
  const td = el("td", {}, el("strong", {}, main));
  if (sub) td.append(el("small", {}, sub));
  return td;
}

function booksTable() {
  const rows = data.books.filter((b) => b.match).map((b) => {
    const issue = button("Issue", () => issueDialog(b.id), `Issue ${b.title}`);
    issue.disabled = b.available === 0;
    return el("tr", {}, titled(b.title, b.author),
      cell("Category", b.category || "None"), cell("ISBN", b.isbn || "None", "num"),
      cell("Available", `${b.available} of ${b.copies}`, "num"),
      actions(issue, button("Edit", () => bookDialog(b), `Edit ${b.title}`),
        button("Remove", () => removeDialog("book", b.id, b.title), `Remove ${b.title}`)));
  });
  return table(["Book", "Category", "ISBN", "Available", ""], rows,
    query ? `No books match “${query}”.` : "No books yet. Choose Add book to start.");
}

function membersTable() {
  const rows = data.members.map((m) => el("tr", {}, titled(m.name),
    cell("Email", m.email || "None"), cell("Phone", m.phone || "None", "num"),
    cell("Books on loan", `${m.loans} of ${data.maxLoans}`, "num"),
    actions(button("Edit", () => memberDialog(m), `Edit ${m.name}`),
      button("Remove", () => removeDialog("member", m.id, m.name), `Remove ${m.name}`))));
  return table(["Member", "Email", "Phone", "Books on loan", ""], rows,
    "No members yet. Choose Add member to start.");
}

function loansTable() {
  const rows = data.loans.filter((l) => l.open || showReturned)
    .sort((a, b) => b.open - a.open || a.due.localeCompare(b.due))
    .map((l) => el("tr", {}, titled(l.book, l.member),
      cell("Issued", showDate(l.issued), "date"),
      cell("Due", showDate(l.due) + (l.overdue ? ", overdue" : ""), `date${l.overdue ? " late" : ""}`),
      cell("Fine", money(l.fine), `num${l.overdue ? " late" : ""}`),
      l.open ? actions(button("Return", () => returnBook(l), `Return ${l.book} from ${l.member}`))
             : cell("Returned", showDate(l.returned), "date")));
  return table(["Book and member", "Issued", "Due", "Fine", showReturned ? "Returned" : ""], rows,
    "Nothing is on loan. Choose Issue book to lend one.");
}

function drawFilter() {
  const box = $("filter");
  if (view === "books") {
    box.replaceChildren(el("input", {
      type: "search", value: query, placeholder: "Search title, author, ISBN or category",
      "aria-label": "Search books",
      oninput: (e) => { query = e.target.value.trim(); draw(); },
    }));
  } else if (view === "loans") {
    box.replaceChildren(el("label", { className: "check" }, el("input", {
      type: "checkbox", checked: showReturned,
      onchange: (e) => { showReturned = e.target.checked; draw(); },
    }), "Show returned books"));
  } else box.replaceChildren();
}

const VIEWS = {
  books:   { table: booksTable,   action: "Add book",   run: () => bookDialog() },
  loans:   { table: loansTable,   action: "Issue book", run: () => issueDialog() },
  members: { table: membersTable, action: "Add member", run: () => memberDialog() },
};

function draw() {
  data = JSON.parse(callText("api_json", query, today()));
  const copies = data.books.reduce((n, b) => n + b.copies, 0);
  const open = data.loans.filter((l) => l.open);
  const late = open.filter((l) => l.overdue).length;
  $("summary").textContent = `${open.length} of ${copies} ${copies === 1 ? "copy" : "copies"} on loan, ${late} overdue`;
  drawShelf();
  $("content").replaceChildren(VIEWS[view].table());
  $("main-action").textContent = VIEWS[view].action;
}

function show(name) {
  view = name;
  for (const b of document.querySelectorAll("nav button")) {
    if (b.dataset.view === name) b.setAttribute("aria-current", "page");
    else b.removeAttribute("aria-current");
  }
  drawFilter();
  draw();
}

let toastTimer;
function toast(message) {
  $("toast").textContent = message;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { $("toast").textContent = ""; }, 5000);
}

function changed(message) {
  save();
  draw();
  toast(storageWorks ? message : `${message} This browser is not saving data, so download a copy before you leave.`);
}

/* ---------- dialogs ---------- */

let onSubmit;

function openDialog({ title, submit, fields = [], text, run }) {
  $("dialog-title").textContent = title;
  $("submit").textContent = submit;
  $("form-error").textContent = "";
  $("fields").replaceChildren(...(text ? [el("p", {}, text)] : []), ...fields.map((f) => {
    const input = f.options
      ? el("select", { name: f.name }, ...f.options.map((o) => el("option", { value: o.value }, o.text)))
      : el("input", { name: f.name, type: f.type || "text", autocomplete: "off" });
    if (f.value !== undefined) input.value = f.value;
    return el("label", {}, el("span", {}, f.label), input);
  }));
  onSubmit = run;
  $("dialog").showModal();
}

$("form").addEventListener("submit", (event) => {
  event.preventDefault();
  try {
    const message = onSubmit(Object.fromEntries(new FormData(event.target)));
    $("dialog").close();
    changed(message);
  } catch (error) {
    $("form-error").textContent = error.message;
  }
});
$("cancel").onclick = () => $("dialog").close();

function bookDialog(b) {
  openDialog({
    title: b ? "Edit book" : "Add book", submit: b ? "Save book" : "Add book",
    fields: [
      { name: "title", label: "Title", value: b?.title },
      { name: "author", label: "Author", value: b?.author },
      { name: "isbn", label: "ISBN (optional)", value: b?.isbn },
      { name: "category", label: "Category (optional)", value: b?.category },
      { name: "copies", label: "Copies", type: "number", value: b?.copies ?? 1 },
    ],
    run: (f) => {
      const copies = Number(f.copies);
      attempt("api_put_book", b?.id ?? 0, f.title, f.author, f.isbn, f.category,
        Number.isInteger(copies) && copies <= 999 ? copies : 0);
      return b ? "Book saved." : "Book added.";
    },
  });
}

function memberDialog(m) {
  openDialog({
    title: m ? "Edit member" : "Add member", submit: m ? "Save member" : "Add member",
    fields: [
      { name: "name", label: "Name", value: m?.name },
      { name: "email", label: "Email (optional)", type: "email", value: m?.email },
      { name: "phone", label: "Phone (optional)", type: "tel", value: m?.phone },
    ],
    run: (f) => {
      attempt("api_put_member", m?.id ?? 0, f.name, f.email, f.phone);
      return m ? "Member saved." : "Member added.";
    },
  });
}

function issueDialog(bookId) {
  const books = data.books.filter((b) => b.available > 0);
  if (!books.length) return toast("No books are available to issue.");
  if (!data.members.length) return toast("Add a member before issuing a book.");
  openDialog({
    title: "Issue book", submit: "Issue book",
    text: `Books are due back after ${data.loanDays} days. Late returns cost ${money(data.finePerDay)} a day.`,
    fields: [
      { name: "book", label: "Book", value: bookId, options: books.map((b) => ({ value: b.id, text: b.title })) },
      { name: "member", label: "Member", options: data.members.map((m) => ({ value: m.id, text: `${m.name} (${m.loans} of ${data.maxLoans} books)` })) },
    ],
    run: (f) => {
      attempt("api_issue", Number(f.book), Number(f.member), today());
      return "Book issued.";
    },
  });
}

function removeDialog(kind, id, name) {
  openDialog({
    title: `Remove ${kind}?`, submit: `Remove ${kind}`,
    text: `“${name}” will be removed. Past loans stay in the history.`,
    run: () => {
      attempt(`api_remove_${kind}`, id);
      return kind === "book" ? "Book removed." : "Member removed.";
    },
  });
}

function returnBook(loan) {
  try {
    const fine = attempt("api_return", loan.id, today());
    changed(fine ? `Book returned. Fine: ${money(fine)}.` : "Book returned. No fine.");
  } catch (error) {
    toast(error.message);
  }
}

/* ---------- data file ---------- */

$("download").onclick = () => {
  const url = URL.createObjectURL(new Blob([callText("api_save")], { type: "text/plain" }));
  el("a", { href: url, download: "library.dat" }).click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
};
$("open").onclick = () => $("file").click();
$("file").onchange = async (event) => {
  const file = event.target.files[0];
  if (!file) return;
  const text = await file.text();
  event.target.value = "";
  openDialog({
    title: "Open data file?", submit: "Open file",
    text: `“${file.name}” will replace everything in the library now.`,
    run: () => { attempt("api_load", text); return "Data file opened."; },
  });
};
$("clear").onclick = () => openDialog({
  title: "Erase everything?", submit: "Erase everything",
  text: "All books, members and loans will be deleted from this browser. This cannot be undone.",
  run: () => { c.api_clear(); return "Library erased."; },
});

/* ---------- start ---------- */

for (const b of document.querySelectorAll("nav button")) b.onclick = () => show(b.dataset.view);
$("main-action").onclick = () => VIEWS[view].run();
$("main-action").disabled = false;
start();
show("books");
