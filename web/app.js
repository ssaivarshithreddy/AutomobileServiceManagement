/* ==========================================================================
   AutoCare — Production Frontend Controller connected to C REST Backend
   ========================================================================== */

const state = {
  allRecords: [],
  displayedRecords: [],
  regularCustomers: [],
  fileName: "service_records.dat",
  activeTab: "registry", // "registry" | "regular" | "high-cost" | "summary"
  sortOrder: null,       // "desc" | "asc" | null
  editingServiceId: null,
  deletingServiceId: null,
  historyVehicle: null,
  isSubmitting: false,
};

const els = {
  fileStatusText: document.getElementById("fileStatusText"),
  kpiCount: document.getElementById("kpiCount"),
  kpiUniqueMeta: document.getElementById("kpiUniqueMeta"),
  kpiRegularMeta: document.getElementById("kpiRegularMeta"),
  kpiRevenue: document.getElementById("kpiRevenue"),
  kpiBreakdown: document.getElementById("kpiBreakdown"),
  kpiAverage: document.getElementById("kpiAverage"),
  kpiHighest: document.getElementById("kpiHighest"),
  kpiHighestVehicle: document.getElementById("kpiHighestVehicle"),

  tabBtns: document.querySelectorAll(".tab-btn"),
  registryControls: document.getElementById("registryControls"),
  highCostBar: document.getElementById("highCostBar"),
  summarySection: document.getElementById("summarySection"),

  searchInput: document.getElementById("searchInput"),
  btnClearSearch: document.getElementById("btnClearSearch"),
  btnSortDesc: document.getElementById("btnSortDesc"),
  btnSortAsc: document.getElementById("btnSortAsc"),

  thresholdInput: document.getElementById("thresholdInput"),
  btnApplyThreshold: document.getElementById("btnApplyThreshold"),
  presetChips: document.querySelectorAll(".chip"),

  summaryDateInput: document.getElementById("summaryDateInput"),
  btnRunSummary: document.getElementById("btnRunSummary"),
  btnSummaryAll: document.getElementById("btnSummaryAll"),
  summaryDateLabel: document.getElementById("summaryDateLabel"),
  sumVehicles: document.getElementById("sumVehicles"),
  sumParts: document.getElementById("sumParts"),
  sumLabour: document.getElementById("sumLabour"),
  sumTotal: document.getElementById("sumTotal"),

  tableTitle: document.getElementById("tableTitle"),
  tableCountBadge: document.getElementById("tableCountBadge"),
  tableHead: document.getElementById("tableHead"),
  recordsTbody: document.getElementById("recordsTbody"),
  emptyState: document.getElementById("emptyState"),
  emptyTitle: document.getElementById("emptyTitle"),
  emptyDesc: document.getElementById("emptyDesc"),

  btnExportCsv: document.getElementById("btnExportCsv"),
  btnReload: document.getElementById("btnReload"),
  btnSave: document.getElementById("btnSave"),
  btnOpenRegister: document.getElementById("btnOpenRegister"),

  formModal: document.getElementById("formModal"),
  formModalTitle: document.getElementById("formModalTitle"),
  formModalSub: document.getElementById("formModalSub"),
  returningBanner: document.getElementById("returningBanner"),
  returningBannerText: document.getElementById("returningBannerText"),
  btnCloseFormModal: document.getElementById("btnCloseFormModal"),
  btnCancelForm: document.getElementById("btnCancelForm"),
  vehicleForm: document.getElementById("vehicleForm"),
  formAlert: document.getElementById("formAlert"),
  fVehicleNumber: document.getElementById("fVehicleNumber"),
  fCustomerName: document.getElementById("fCustomerName"),
  fCustomerPhone: document.getElementById("fCustomerPhone"),
  fVehicleModel: document.getElementById("fVehicleModel"),
  fServiceType: document.getElementById("fServiceType"),
  fStatus: document.getElementById("fStatus"),
  fServiceDate: document.getElementById("fServiceDate"),
  fPartsCost: document.getElementById("fPartsCost"),
  fLabourCost: document.getElementById("fLabourCost"),
  liveTotalPreview: document.getElementById("liveTotalPreview"),
  btnSubmitForm: document.getElementById("btnSubmitForm"),

  historyModal: document.getElementById("historyModal"),
  btnCloseHistory: document.getElementById("btnCloseHistory"),
  btnCloseHistoryFoot: document.getElementById("btnCloseHistoryFoot"),
  btnLogVisitFromHistory: document.getElementById("btnLogVisitFromHistory"),
  historyTitle: document.getElementById("historyTitle"),
  historySub: document.getElementById("historySub"),
  histVisits: document.getElementById("histVisits"),
  histSpend: document.getElementById("histSpend"),
  historyList: document.getElementById("historyList"),

  invoiceModal: document.getElementById("invoiceModal"),
  btnCloseInvoice: document.getElementById("btnCloseInvoice"),
  btnCloseInvoiceFoot: document.getElementById("btnCloseInvoiceFoot"),
  btnPrintInvoice: document.getElementById("btnPrintInvoice"),
  invoiceIdTag: document.getElementById("invoiceIdTag"),
  invoiceTitle: document.getElementById("invoiceTitle"),
  invCustomer: document.getElementById("invCustomer"),
  invPhone: document.getElementById("invPhone"),
  invModel: document.getElementById("invModel"),
  invService: document.getElementById("invService"),
  invStatus: document.getElementById("invStatus"),
  invDate: document.getElementById("invDate"),
  invParts: document.getElementById("invParts"),
  invLabour: document.getElementById("invLabour"),
  invTotal: document.getElementById("invTotal"),

  confirmModal: document.getElementById("confirmModal"),
  btnCloseConfirm: document.getElementById("btnCloseConfirm"),
  btnCancelConfirm: document.getElementById("btnCancelConfirm"),
  btnConfirmDelete: document.getElementById("btnConfirmDelete"),
  confirmVnum: document.getElementById("confirmVnum"),

  toastStack: document.getElementById("toastStack"),
};

/* ==========================================================================
   Helpers
   ========================================================================== */

function escapeHtml(str) {
  return String(str || "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;")
    .replace(/'/g, "&#39;");
}

function formatINR(amount) {
  const num = Number(amount) || 0;
  return `INR ${num.toLocaleString("en-IN", { minimumFractionDigits: 2, maximumFractionDigits: 2 })}`;
}

function toInputDate(ddmmyyyy) {
  const parts = String(ddmmyyyy || "").split("-");
  if (parts.length !== 3) return "";
  return `${parts[2]}-${parts[1].padStart(2, "0")}-${parts[0].padStart(2, "0")}`;
}

function toDisplayDate(yyyymmdd) {
  const parts = String(yyyymmdd || "").split("-");
  if (parts.length !== 3) return yyyymmdd;
  return `${parts[2]}-${parts[1]}-${parts[0]}`;
}

function todayInputDate() {
  const d = new Date();
  const y = d.getFullYear();
  const m = String(d.getMonth() + 1).padStart(2, "0");
  const day = String(d.getDate()).padStart(2, "0");
  return `${y}-${m}-${day}`;
}

function statusClass(status) {
  if (status === "In Progress") return "in-progress";
  if (status === "Delivered") return "delivered";
  return "completed";
}

function showToast(message, type = "success") {
  const toast = document.createElement("div");
  toast.className = `toast ${type}`;
  toast.innerHTML = `<span class="toast-dot"></span><span>${escapeHtml(message)}</span>`;
  els.toastStack.appendChild(toast);
  setTimeout(() => {
    toast.style.opacity = "0";
    toast.style.transform = "translateY(8px)";
    toast.style.transition = "opacity 0.18s ease, transform 0.18s ease";
    setTimeout(() => toast.remove(), 200);
  }, 3200);
}

async function apiRequest(url, options = {}) {
  const res = await fetch(url, {
    headers: { "Content-Type": "application/json" },
    ...options,
  });
  const data = await res.json();
  if (!res.ok || data.ok === false) {
    throw new Error(data.error || `Request failed (${res.status})`);
  }
  return data;
}

/* ==========================================================================
   Rendering
   ========================================================================== */

function updateKPIs(records) {
  const count = records.length;
  let totalRevenue = 0;
  let totalParts = 0;
  let totalLabour = 0;
  let highest = null;

  const visitMap = new Map();
  for (const r of records) {
    totalRevenue += r.totalServiceCost;
    totalParts += r.partsCost;
    totalLabour += r.labourCost;
    if (!highest || r.totalServiceCost > highest.totalServiceCost) {
      highest = r;
    }
    visitMap.set(r.vehicleNumber, (visitMap.get(r.vehicleNumber) || 0) + 1);
  }

  const uniqueVehicles = visitMap.size;
  let regularCount = 0;
  for (const v of visitMap.values()) {
    if (v >= 2) regularCount++;
  }

  const avg = count > 0 ? totalRevenue / count : 0;

  els.fileStatusText.textContent = `${state.fileName} • ${count} visit${count === 1 ? "" : "s"}`;
  els.kpiCount.textContent = String(count);
  els.kpiUniqueMeta.textContent = `${uniqueVehicles} unique vehicle${uniqueVehicles === 1 ? "" : "s"}`;
  els.kpiRegularMeta.textContent = `${regularCount} regular returning vehicle${regularCount === 1 ? "" : "s"}`;
  els.kpiRevenue.textContent = formatINR(totalRevenue);
  els.kpiBreakdown.textContent = `Parts ${formatINR(totalParts)} • Labour ${formatINR(totalLabour)}`;
  els.kpiAverage.textContent = formatINR(avg);
  els.kpiHighest.textContent = formatINR(highest ? highest.totalServiceCost : 0);
  els.kpiHighestVehicle.textContent = highest
    ? `${highest.vehicleNumber} (${highest.vehicleModel})`
    : "No records yet";
}

function setServiceTableHead() {
  els.tableHead.innerHTML = `
    <tr>
      <th>Vehicle No.</th>
      <th>Customer &amp; Model</th>
      <th>Service &amp; Status</th>
      <th>Date</th>
      <th class="num">Parts</th>
      <th class="num">Labour</th>
      <th class="num">Total Cost</th>
      <th class="actions-col">Actions</th>
    </tr>
  `;
}

function setRegularTableHead() {
  els.tableHead.innerHTML = `
    <tr>
      <th>Vehicle No.</th>
      <th>Customer &amp; Contact</th>
      <th>Vehicle Model</th>
      <th>Visits</th>
      <th>Last Service</th>
      <th class="num">Lifetime Spend</th>
      <th class="actions-col">Actions</th>
    </tr>
  `;
}

function renderRecordsTable(records, emptyTitle, emptyDesc) {
  setServiceTableHead();
  els.tableCountBadge.textContent = `${records.length} visit${records.length === 1 ? "" : "s"}`;
  els.recordsTbody.innerHTML = "";

  if (records.length === 0) {
    els.emptyTitle.textContent = emptyTitle || "No matching service records";
    els.emptyDesc.textContent = emptyDesc || "Log a new service visit or adjust your search and filter criteria.";
    els.emptyState.classList.remove("hidden");
    return;
  }

  els.emptyState.classList.add("hidden");

  const fragment = document.createDocumentFragment();
  for (const r of records) {
    const tr = document.createElement("tr");
    const isHigh = r.totalServiceCost >= 10000;
    const isRegular = (r.visitCount || 1) >= 2;
    const phoneLine = r.customerPhone ? ` • ${escapeHtml(r.customerPhone)}` : "";
    const statusText = r.status || "Completed";

    tr.innerHTML = `
      <td>
        <div class="vnum-cell">
          <button class="vnum-badge clickable mono" data-action="history" data-vnum="${escapeHtml(r.vehicleNumber)}" type="button" title="View full service history">${escapeHtml(r.vehicleNumber)}</button>
          ${isRegular ? `<span class="regular-badge" title="Returning customer">${r.visitCount}x</span>` : ""}
        </div>
      </td>
      <td>
        <div class="customer-primary">${escapeHtml(r.customerName)}</div>
        <div class="model-sub">${escapeHtml(r.vehicleModel)}${phoneLine}</div>
      </td>
      <td>
        <div class="service-stack">
          <span class="service-pill">${escapeHtml(r.serviceType)}</span>
          <span class="status-badge ${statusClass(statusText)}">${escapeHtml(statusText)}</span>
        </div>
      </td>
      <td class="mono">${escapeHtml(r.serviceDate)}</td>
      <td class="num mono">${formatINR(r.partsCost)}</td>
      <td class="num mono">${formatINR(r.labourCost)}</td>
      <td class="num mono cost-total ${isHigh ? "cost-high" : ""}">${formatINR(r.totalServiceCost)}</td>
      <td class="actions-col">
        <div class="row-actions">
          <button class="action-btn" data-action="history" data-vnum="${escapeHtml(r.vehicleNumber)}" type="button">History</button>
          <button class="action-btn" data-action="invoice" data-id="${r.serviceId}" type="button">Invoice</button>
          <button class="action-btn" data-action="edit" data-id="${r.serviceId}" type="button">Edit</button>
          <button class="action-btn delete" data-action="delete" data-id="${r.serviceId}" type="button">Remove</button>
        </div>
      </td>
    `;
    fragment.appendChild(tr);
  }
  els.recordsTbody.appendChild(fragment);
}

function renderRegularCustomersTable(customers) {
  setRegularTableHead();
  els.tableCountBadge.textContent = `${customers.length} vehicle${customers.length === 1 ? "" : "s"}`;
  els.recordsTbody.innerHTML = "";

  if (customers.length === 0) {
    els.emptyTitle.textContent = "No customers yet";
    els.emptyDesc.textContent = "Log service visits to build your regular customer directory.";
    els.emptyState.classList.remove("hidden");
    return;
  }

  els.emptyState.classList.add("hidden");
  const fragment = document.createDocumentFragment();

  for (const c of customers) {
    const tr = document.createElement("tr");
    tr.innerHTML = `
      <td>
        <button class="vnum-badge clickable mono" data-action="history" data-vnum="${escapeHtml(c.vehicleNumber)}" type="button">${escapeHtml(c.vehicleNumber)}</button>
      </td>
      <td>
        <div class="customer-primary">${escapeHtml(c.customerName)}</div>
        <div class="model-sub mono">${escapeHtml(c.customerPhone || "No phone saved")}</div>
      </td>
      <td>${escapeHtml(c.vehicleModel)}</td>
      <td>
        <span class="${c.isRegular ? "regular-badge" : "record-pill mono"}">${c.visitCount} visit${c.visitCount === 1 ? "" : "s"}</span>
      </td>
      <td>
        <div class="customer-primary">${escapeHtml(c.lastServiceType)}</div>
        <div class="model-sub mono">${escapeHtml(c.lastServiceDate)}</div>
      </td>
      <td class="num mono cost-total">${formatINR(c.totalSpend)}</td>
      <td class="actions-col">
        <div class="row-actions">
          <button class="action-btn" data-action="history" data-vnum="${escapeHtml(c.vehicleNumber)}" type="button">History</button>
          <button class="action-btn" data-action="new-visit" data-vnum="${escapeHtml(c.vehicleNumber)}" type="button">+ New Visit</button>
        </div>
      </td>
    `;
    fragment.appendChild(tr);
  }
  els.recordsTbody.appendChild(fragment);
}

/* ==========================================================================
   Data Fetching Flows
   ========================================================================== */

async function loadAllRecords() {
  try {
    const data = await apiRequest("/api/records");
    state.allRecords = data.records || [];
    state.fileName = data.fileName || "service_records.dat";
    updateKPIs(state.allRecords);

    if (state.activeTab === "registry") {
      await applyCurrentSearch();
    } else if (state.activeTab === "regular") {
      await loadRegularCustomers();
    } else if (state.activeTab === "high-cost") {
      await applyHighCostFilter();
    } else if (state.activeTab === "summary") {
      await runDailySummary();
    }
  } catch (err) {
    showToast(err.message, "error");
  }
}

async function applyCurrentSearch() {
  const q = els.searchInput.value.trim();
  els.btnClearSearch.classList.toggle("hidden", q.length === 0);

  if (!q) {
    els.tableTitle.textContent = "Service Records";
    state.displayedRecords = state.allRecords;
    renderRecordsTable(
      state.displayedRecords,
      "No service visits logged yet",
      "Click 'Log Service Visit' to add your first customer vehicle."
    );
    return;
  }

  try {
    const data = await apiRequest(`/api/records/search?q=${encodeURIComponent(q)}`);
    state.displayedRecords = data.records || [];
    els.tableTitle.textContent = `Search Results for "${q}"`;
    renderRecordsTable(
      state.displayedRecords,
      `No vehicle matching "${q}"`,
      "Try checking the registration number, customer name, or phone."
    );
  } catch (err) {
    showToast(err.message, "error");
  }
}

async function loadRegularCustomers() {
  try {
    const data = await apiRequest("/api/customers/regular");
    state.regularCustomers = data.customers || [];
    els.tableTitle.textContent = `Customer Directory (${data.regularCount || 0} Regular Returning)`;
    renderRegularCustomersTable(state.regularCustomers);
  } catch (err) {
    showToast(err.message, "error");
  }
}

async function runQuickSort(order) {
  try {
    const data = await apiRequest(`/api/records/sort?order=${encodeURIComponent(order)}`, {
      method: "POST",
    });
    state.allRecords = data.records || [];
    state.sortOrder = order;
    els.btnSortDesc.classList.toggle("active", order === "desc");
    els.btnSortAsc.classList.toggle("active", order === "asc");
    updateKPIs(state.allRecords);
    await applyCurrentSearch();
    showToast(data.message || "QuickSort applied");
  } catch (err) {
    showToast(err.message, "error");
  }
}

async function applyHighCostFilter() {
  const raw = els.thresholdInput.value.trim();
  const threshold = Number(raw);
  if (raw === "" || Number.isNaN(threshold) || threshold < 0) {
    showToast("Please enter a valid non-negative threshold amount.", "error");
    return;
  }

  els.presetChips.forEach((chip) => {
    chip.classList.toggle("active", Number(chip.dataset.threshold) === threshold);
  });

  try {
    const data = await apiRequest(`/api/records/high-cost?threshold=${encodeURIComponent(threshold)}`);
    state.displayedRecords = data.records || [];
    els.tableTitle.textContent = `High-Cost Services (> ${formatINR(threshold)})`;
    renderRecordsTable(
      state.displayedRecords,
      `No services exceeding ${formatINR(threshold)}`,
      "Lower the threshold amount to see more records."
    );
  } catch (err) {
    showToast(err.message, "error");
  }
}

async function runDailySummary(forceAll = false) {
  const rawDate = forceAll ? "" : els.summaryDateInput.value.trim();
  const query = rawDate ? `?date=${encodeURIComponent(toDisplayDate(rawDate))}` : "";

  try {
    const data = await apiRequest(`/api/summary${query}`);
    els.summaryDateLabel.textContent = rawDate
      ? `Report Date: ${data.date}`
      : "Showing: All Dates";
    els.sumVehicles.textContent = String(data.totalVehicles || 0);
    els.sumParts.textContent = formatINR(data.totalPartsRevenue || 0);
    els.sumLabour.textContent = formatINR(data.totalLabourRevenue || 0);
    els.sumTotal.textContent = formatINR(data.totalRevenue || 0);

    state.displayedRecords = data.records || [];
    els.tableTitle.textContent = rawDate
      ? `Services on ${data.date}`
      : "All Serviced Vehicles (Summary)";
    renderRecordsTable(
      state.displayedRecords,
      rawDate ? `No services recorded on ${data.date}` : "No records available",
      "Select another date or click 'All Dates' to view full summary."
    );
  } catch (err) {
    showToast(err.message, "error");
  }
}

/* ==========================================================================
   Tabs
   ========================================================================== */

function switchTab(tabName) {
  state.activeTab = tabName;
  els.tabBtns.forEach((btn) => {
    const active = btn.dataset.tab === tabName;
    btn.classList.toggle("active", active);
    btn.setAttribute("aria-selected", active ? "true" : "false");
  });

  els.registryControls.classList.toggle("hidden", tabName !== "registry");
  els.highCostBar.classList.toggle("hidden", tabName !== "high-cost");
  els.summarySection.classList.toggle("hidden", tabName !== "summary");

  if (tabName === "registry") {
    applyCurrentSearch();
  } else if (tabName === "regular") {
    loadRegularCustomers();
  } else if (tabName === "high-cost") {
    applyHighCostFilter();
  } else if (tabName === "summary") {
    runDailySummary();
  }
}

/* ==========================================================================
   Modals: Register / Repeat Visit / Edit, History, Invoice, Delete
   ========================================================================== */

function updateLivePreview() {
  const parts = Math.max(0, Number(els.fPartsCost.value) || 0);
  const labour = Math.max(0, Number(els.fLabourCost.value) || 0);
  els.liveTotalPreview.textContent = formatINR(parts + labour);
}

function showFormAlert(msg) {
  if (!msg) {
    els.formAlert.classList.add("hidden");
    els.formAlert.textContent = "";
  } else {
    els.formAlert.textContent = msg;
    els.formAlert.classList.remove("hidden");
  }
}

function checkReturningVehicleAutofill(vnum) {
  if (state.editingServiceId !== null) {
    els.returningBanner.classList.add("hidden");
    return;
  }
  const normalized = vnum.trim().toUpperCase();
  const matches = state.allRecords.filter((r) => r.vehicleNumber === normalized);
  if (matches.length > 0) {
    const latest = matches[matches.length - 1];
    els.returningBannerText.textContent =
      `Returning regular vehicle (${matches.length} prior visit${matches.length === 1 ? "" : "s"}) — Customer & model auto-filled.`;
    els.returningBanner.classList.remove("hidden");
    if (!els.fCustomerName.value.trim()) els.fCustomerName.value = latest.customerName;
    if (!els.fCustomerPhone.value.trim() && latest.customerPhone) els.fCustomerPhone.value = latest.customerPhone;
    if (!els.fVehicleModel.value.trim()) els.fVehicleModel.value = latest.vehicleModel;
  } else {
    els.returningBanner.classList.add("hidden");
  }
}

function openRegisterModal(prefillVnum = "") {
  state.editingServiceId = null;
  els.formModalTitle.textContent = "Log Service Visit";
  els.formModalSub.textContent = "Enter vehicle number — returning customers auto-fill";
  els.btnSubmitForm.textContent = "Save Visit";
  els.vehicleForm.reset();
  els.fVehicleNumber.disabled = false;
  els.fStatus.value = "In Progress";
  els.fServiceDate.value = todayInputDate();
  showFormAlert("");
  els.returningBanner.classList.add("hidden");

  if (prefillVnum) {
    els.fVehicleNumber.value = prefillVnum;
    checkReturningVehicleAutofill(prefillVnum);
  }

  updateLivePreview();
  els.formModal.classList.remove("hidden");
  if (prefillVnum) {
    els.fServiceType.focus();
  } else {
    els.fVehicleNumber.focus();
  }
}

function openEditModal(serviceId) {
  const rec = state.allRecords.find((r) => r.serviceId === Number(serviceId));
  if (!rec) return;

  state.editingServiceId = rec.serviceId;
  els.formModalTitle.textContent = `Update Visit #${rec.serviceId} (${rec.vehicleNumber})`;
  els.formModalSub.textContent = "Modify service details and recalculate bill via pointer";
  els.btnSubmitForm.textContent = "Save Changes";
  els.returningBanner.classList.add("hidden");

  els.fVehicleNumber.value = rec.vehicleNumber;
  els.fVehicleNumber.disabled = true;
  els.fCustomerName.value = rec.customerName;
  els.fCustomerPhone.value = rec.customerPhone || "";
  els.fVehicleModel.value = rec.vehicleModel;
  els.fServiceType.value = rec.serviceType;
  els.fStatus.value = rec.status || "Completed";
  els.fServiceDate.value = toInputDate(rec.serviceDate);
  els.fPartsCost.value = rec.partsCost.toFixed(2);
  els.fLabourCost.value = rec.labourCost.toFixed(2);

  showFormAlert("");
  updateLivePreview();
  els.formModal.classList.remove("hidden");
  els.fServiceType.focus();
}

function closeFormModal() {
  els.formModal.classList.add("hidden");
}

async function openHistoryModal(vnum) {
  try {
    const data = await apiRequest(`/api/vehicles/history?vehicleNumber=${encodeURIComponent(vnum)}`);
    state.historyVehicle = data.vehicleNumber;
    els.historyTitle.textContent = data.vehicleNumber;
    const phonePart = data.customerPhone ? ` • ${data.customerPhone}` : "";
    els.historySub.textContent = `${data.customerName || "Unknown"} (${data.vehicleModel || "Vehicle"})${phonePart}`;
    els.histVisits.textContent = String(data.visitCount || 0);
    els.histSpend.textContent = formatINR(data.totalSpend || 0);

    els.historyList.innerHTML = "";
    const recs = data.records || [];
    for (const r of recs) {
      const div = document.createElement("div");
      div.className = "history-item";
      const st = r.status || "Completed";
      div.innerHTML = `
        <div class="history-item-main">
          <div class="history-item-top">
            <span class="mono" style="font-size:0.75rem;color:var(--text-muted)">#${r.serviceId}</span>
            <span class="service-pill">${escapeHtml(r.serviceType)}</span>
            <span class="status-badge ${statusClass(st)}">${escapeHtml(st)}</span>
          </div>
          <div class="history-item-meta mono">
            ${escapeHtml(r.serviceDate)} • Parts ${formatINR(r.partsCost)} + Labour ${formatINR(r.labourCost)}
          </div>
        </div>
        <div class="history-item-right">
          <strong class="mono">${formatINR(r.totalServiceCost)}</strong>
          <button class="action-btn" data-hist-invoice="${r.serviceId}" type="button">Invoice</button>
        </div>
      `;
      els.historyList.appendChild(div);
    }

    els.historyModal.classList.remove("hidden");
  } catch (err) {
    showToast(err.message, "error");
  }
}

function closeHistoryModal() {
  els.historyModal.classList.add("hidden");
}

function openInvoiceModal(serviceId) {
  const rec = state.allRecords.find((r) => r.serviceId === Number(serviceId));
  if (!rec) return;

  els.invoiceIdTag.textContent = `AUTOMOBILE SERVICE INVOICE • #${rec.serviceId}`;
  els.invoiceTitle.textContent = rec.vehicleNumber;
  els.invCustomer.textContent = rec.customerName;
  els.invPhone.textContent = rec.customerPhone || "—";
  els.invModel.textContent = rec.vehicleModel;
  els.invService.textContent = rec.serviceType;
  els.invStatus.textContent = rec.status || "Completed";
  els.invDate.textContent = rec.serviceDate;
  els.invParts.textContent = formatINR(rec.partsCost);
  els.invLabour.textContent = formatINR(rec.labourCost);
  els.invTotal.textContent = formatINR(rec.totalServiceCost);
  els.invoiceModal.classList.remove("hidden");
}

function closeInvoiceModal() {
  els.invoiceModal.classList.add("hidden");
}

function openConfirmDelete(serviceId) {
  const rec = state.allRecords.find((r) => r.serviceId === Number(serviceId));
  state.deletingServiceId = Number(serviceId);
  els.confirmVnum.textContent = rec ? `#${rec.serviceId} (${rec.vehicleNumber})` : `#${serviceId}`;
  els.confirmModal.classList.remove("hidden");
}

function closeConfirmModal() {
  state.deletingServiceId = null;
  els.confirmModal.classList.add("hidden");
}

/* ==========================================================================
   Event Listeners
   ========================================================================== */

els.tabBtns.forEach((btn) => {
  btn.addEventListener("click", () => switchTab(btn.dataset.tab));
});

let searchTimer = null;
els.searchInput.addEventListener("input", () => {
  clearTimeout(searchTimer);
  searchTimer = setTimeout(applyCurrentSearch, 140);
});

els.btnClearSearch.addEventListener("click", () => {
  els.searchInput.value = "";
  applyCurrentSearch();
  els.searchInput.focus();
});

els.btnSortDesc.addEventListener("click", () => runQuickSort("desc"));
els.btnSortAsc.addEventListener("click", () => runQuickSort("asc"));

els.btnApplyThreshold.addEventListener("click", applyHighCostFilter);
els.thresholdInput.addEventListener("keydown", (e) => {
  if (e.key === "Enter") {
    e.preventDefault();
    applyHighCostFilter();
  }
});

els.presetChips.forEach((chip) => {
  chip.addEventListener("click", () => {
    els.thresholdInput.value = chip.dataset.threshold;
    applyHighCostFilter();
  });
});

els.btnRunSummary.addEventListener("click", () => runDailySummary(false));
els.btnSummaryAll.addEventListener("click", () => {
  els.summaryDateInput.value = "";
  runDailySummary(true);
});

els.btnExportCsv.addEventListener("click", () => {
  window.location.href = "/api/export/csv";
});

els.btnSave.addEventListener("click", async () => {
  try {
    const data = await apiRequest("/api/storage/save", { method: "POST" });
    showToast(data.message || "Saved to file");
  } catch (err) {
    showToast(err.message, "error");
  }
});

els.btnReload.addEventListener("click", async () => {
  try {
    const data = await apiRequest("/api/storage/load", { method: "POST" });
    state.allRecords = data.records || [];
    updateKPIs(state.allRecords);
    switchTab(state.activeTab);
    showToast(data.message || "Reloaded from file");
  } catch (err) {
    showToast(err.message, "error");
  }
});

els.btnOpenRegister.addEventListener("click", () => openRegisterModal(""));
els.btnCloseFormModal.addEventListener("click", closeFormModal);
els.btnCancelForm.addEventListener("click", closeFormModal);
els.fPartsCost.addEventListener("input", updateLivePreview);
els.fLabourCost.addEventListener("input", updateLivePreview);

els.fVehicleNumber.addEventListener("input", () => {
  checkReturningVehicleAutofill(els.fVehicleNumber.value);
});

els.vehicleForm.addEventListener("submit", async (e) => {
  e.preventDefault();
  if (state.isSubmitting) return;
  showFormAlert("");

  const payload = {
    serviceId: state.editingServiceId || 0,
    vehicleNumber: els.fVehicleNumber.value.trim().toUpperCase(),
    customerName: els.fCustomerName.value.trim(),
    customerPhone: els.fCustomerPhone.value.trim(),
    vehicleModel: els.fVehicleModel.value.trim(),
    serviceType: els.fServiceType.value.trim(),
    status: els.fStatus.value,
    serviceDate: toDisplayDate(els.fServiceDate.value),
    partsCost: Number(els.fPartsCost.value),
    labourCost: Number(els.fLabourCost.value),
  };

  if (!payload.vehicleNumber || !payload.customerName || !payload.vehicleModel || !payload.serviceType) {
    showFormAlert("Please fill in vehicle number, customer name, model, and service type.");
    return;
  }
  if (!els.fServiceDate.value) {
    showFormAlert("Please select a valid service date.");
    return;
  }
  if (Number.isNaN(payload.partsCost) || payload.partsCost < 0 || Number.isNaN(payload.labourCost) || payload.labourCost < 0) {
    showFormAlert("Parts cost and labour cost must be non-negative numbers.");
    return;
  }

  state.isSubmitting = true;
  els.btnSubmitForm.disabled = true;

  try {
    const isEdit = state.editingServiceId !== null;
    const data = await apiRequest("/api/records", {
      method: isEdit ? "PUT" : "POST",
      body: JSON.stringify(payload),
    });
    closeFormModal();
    showToast(data.message || (isEdit ? "Visit updated" : "Service visit saved"));
    await loadAllRecords();
  } catch (err) {
    showFormAlert(err.message);
  } finally {
    state.isSubmitting = false;
    els.btnSubmitForm.disabled = false;
  }
});

els.recordsTbody.addEventListener("click", (e) => {
  const btn = e.target.closest("button[data-action]");
  if (!btn) return;
  const { action, id, vnum } = btn.dataset;
  if (action === "history") openHistoryModal(vnum);
  if (action === "new-visit") openRegisterModal(vnum);
  if (action === "invoice") openInvoiceModal(id);
  if (action === "edit") openEditModal(id);
  if (action === "delete") openConfirmDelete(id);
});

els.historyList.addEventListener("click", (e) => {
  const btn = e.target.closest("button[data-hist-invoice]");
  if (!btn) return;
  openInvoiceModal(btn.dataset.histInvoice);
});

els.btnCloseHistory.addEventListener("click", closeHistoryModal);
els.btnCloseHistoryFoot.addEventListener("click", closeHistoryModal);
els.btnLogVisitFromHistory.addEventListener("click", () => {
  const vnum = state.historyVehicle || "";
  closeHistoryModal();
  openRegisterModal(vnum);
});

els.btnCloseInvoice.addEventListener("click", closeInvoiceModal);
els.btnCloseInvoiceFoot.addEventListener("click", closeInvoiceModal);
els.btnPrintInvoice.addEventListener("click", () => window.print());

els.btnCloseConfirm.addEventListener("click", closeConfirmModal);
els.btnCancelConfirm.addEventListener("click", closeConfirmModal);
els.btnConfirmDelete.addEventListener("click", async () => {
  if (!state.deletingServiceId) return;
  try {
    const data = await apiRequest(`/api/records?serviceId=${encodeURIComponent(state.deletingServiceId)}`, {
      method: "DELETE",
    });
    closeConfirmModal();
    showToast(data.message || "Visit removed");
    await loadAllRecords();
  } catch (err) {
    showToast(err.message, "error");
  }
});

[els.formModal, els.historyModal, els.invoiceModal, els.confirmModal].forEach((modal) => {
  modal.addEventListener("click", (e) => {
    if (e.target === modal) {
      modal.classList.add("hidden");
    }
  });
});

document.addEventListener("keydown", (e) => {
  if (e.key === "Escape") {
    closeFormModal();
    closeHistoryModal();
    closeInvoiceModal();
    closeConfirmModal();
  }
});

/* Initial Boot */
loadAllRecords();
