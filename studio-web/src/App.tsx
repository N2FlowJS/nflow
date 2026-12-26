import { useEffect, useState } from "react";
import {
  Activity,
  CheckCircle2,
  Download,
  FileText,
  Layers,
  Moon,
  RefreshCw,
  Search,
  Server,
  Settings,
  Sun,
  Trash2,
} from "lucide-react";
import {
  apiFetch,
  ConfigData,
  HealthFull,
  PromptItem,
  ProviderItem,
  StatsData,
  UpdateInfo,
} from "./lib/api";

type TabId = "overview" | "providers" | "traces" | "prompts" | "settings";

export default function App() {
  const [tab, setTab] = useState<TabId>("overview");
  const [dark, setDark] = useState<boolean>(() => localStorage.getItem("nflow-dark") === "1");
  const [baseUrl, setBaseUrl] = useState<string>(() => localStorage.getItem("nflow-url") || "");
  const [apiKey, setApiKey] = useState<string>(() => localStorage.getItem("nflow-key") || "");
  const [health, setHealth] = useState<HealthFull | null>(null);
  const [stats, setStats] = useState<StatsData | null>(null);
  const [providers, setProviders] = useState<ProviderItem[]>([]);
  const [prompts, setPrompts] = useState<PromptItem[]>([]);
  const [traces, setTraces] = useState<Record<string, unknown>[]>([]);
  const [config, setConfig] = useState<ConfigData | null>(null);
  const [updateInfo, setUpdateInfo] = useState<UpdateInfo | null>(null);
  const [traceQuery, setTraceQuery] = useState("");
  const [traceFilter, setTraceFilter] = useState("");
  const [traceResults, setTraceResults] = useState<unknown>(null);
  const [newPromptName, setNewPromptName] = useState("");
  const [newPromptSys, setNewPromptSys] = useState("");
  const [evalInput, setEvalInput] = useState("Say hello in one word");
  const [evalModel, setEvalModel] = useState("default");
  const [evalOut, setEvalOut] = useState<string>("");
  const [provName, setProvName] = useState("");
  const [provPrefix, setProvPrefix] = useState("");
  const [provUrl, setProvUrl] = useState("http://127.0.0.1:11434/v1");
  const [provKey, setProvKey] = useState("");
  const [probeOut, setProbeOut] = useState<string>("");
  const [cmpA, setCmpA] = useState("default");
  const [cmpB, setCmpB] = useState("default");
  const [cmpInput, setCmpInput] = useState("Say hi in one word");
  const [cmpOut, setCmpOut] = useState<string>("");
  const [mcpAgent, setMcpAgent] = useState<"vscode" | "antigravity" | "claude" | "codex" | "opencode">("vscode");
  const [mcpWin, setMcpWin] = useState(false);
  const [status, setStatus] = useState("Connecting...");

  useEffect(() => {
    document.documentElement.classList.toggle("dark", dark);
    localStorage.setItem("nflow-dark", dark ? "1" : "0");
  }, [dark]);

  async function refreshAll() {
    try {
      const [h, s, p, pr, tr, cfg] = await Promise.all([
        apiFetch<HealthFull>(baseUrl, "/api/health/full", undefined, apiKey),
        apiFetch<StatsData>(baseUrl, "/api/stats", undefined, apiKey),
        apiFetch<{ items: ProviderItem[] }>(baseUrl, "/api/providers", undefined, apiKey),
        apiFetch<{ items: PromptItem[] }>(baseUrl, "/api/prompts", undefined, apiKey),
        apiFetch<{ items: Record<string, unknown>[] }>(baseUrl, "/api/traces?limit=50", undefined, apiKey),
        apiFetch<ConfigData>(baseUrl, "/api/config", undefined, apiKey),
      ]);
      setHealth(h);
      setStats(s);
      setProviders(p.items || []);
      setPrompts(pr.items || []);
      setTraces(tr.items || []);
      setConfig(cfg);
      setStatus(`Connected • v${h.version} • nbase: ${h.nbase_reachable ? "reachable" : "offline"}`);
    } catch (err) {
      setHealth(null);
      setStatus(`Offline: ${err instanceof Error ? err.message : String(err)}`);
    }
  }

  useEffect(() => {
    void refreshAll();
    const id = window.setInterval(() => void refreshAll(), 10000);
    return () => window.clearInterval(id);
  }, [baseUrl, apiKey]);

  async function checkUpdate() {
    try {
      setStatus("Checking GitHub Releases...");
      const info = await apiFetch<UpdateInfo>(baseUrl, "/api/admin/update", undefined, apiKey);
      setUpdateInfo(info);
      setStatus(
        info.update_available
          ? `Update available: v${info.current} → v${info.latest}`
          : `Up to date (v${info.current})`
      );
    } catch (err) {
      setStatus(`Update check failed: ${err instanceof Error ? err.message : String(err)}`);
    }
  }

  async function installUpdate() {
    try {
      setStatus("Downloading, verifying SHA-256, and installing...");
      const res = await apiFetch<{ success?: boolean; error?: string; installed?: string }>(
        baseUrl,
        "/api/admin/update",
        { method: "POST", body: "{}" },
        apiKey
      );
      setStatus(
        res.success
          ? `Update v${res.installed ?? ""} verified (SHA-256) and installer launched.`
          : `Update failed: ${res.error ?? "unknown error"}`
      );
    } catch (err) {
      setStatus(`Update install failed: ${err instanceof Error ? err.message : String(err)}`);
    }
  }

  async function resetCircuit(name: string) {
    await apiFetch(baseUrl, `/api/providers/${encodeURIComponent(name)}/reset-circuit`, { method: "POST", body: "{}" }, apiKey);
    await refreshAll();
  }

  async function searchTraces() {
    if (!traceQuery.trim()) return;
    const res = await apiFetch(baseUrl, `/api/traces/search?q=${encodeURIComponent(traceQuery)}&k=20`, undefined, apiKey);
    setTraceResults(res);
  }

  async function savePrompt() {
    if (!newPromptName.trim() || !newPromptSys.trim()) return;
    await apiFetch(
      baseUrl,
      "/api/prompts",
      { method: "POST", body: JSON.stringify({ name: newPromptName.trim(), system: newPromptSys.trim(), user_template: "" }) },
      apiKey
    );
    setNewPromptName("");
    setNewPromptSys("");
    await refreshAll();
  }

  async function deletePrompt(name: string) {
    await apiFetch(baseUrl, `/api/prompts/${encodeURIComponent(name)}`, { method: "DELETE" }, apiKey);
    await refreshAll();
  }

  async function runEval() {
    try {
      const res = await apiFetch(
        baseUrl,
        "/api/evals/run",
        { method: "POST", body: JSON.stringify({ case_id: "studio", model: evalModel, input: evalInput, expected_contains: "" }) },
        apiKey
      );
      setEvalOut(JSON.stringify(res, null, 2));
    } catch (err) {
      setEvalOut(err instanceof Error ? err.message : String(err));
    }
  }

  const tabs: { id: TabId; label: string; icon: React.ReactNode }[] = [
    { id: "overview", label: "Overview", icon: <Activity className="h-3.5 w-3.5" /> },
    { id: "providers", label: `Providers (${providers.length})`, icon: <Server className="h-3.5 w-3.5" /> },
    { id: "traces", label: `Traces (${traces.length})`, icon: <Search className="h-3.5 w-3.5" /> },
    { id: "prompts", label: `Prompts & Evals (${prompts.length})`, icon: <FileText className="h-3.5 w-3.5" /> },
    { id: "settings", label: "Settings & MCP", icon: <Settings className="h-3.5 w-3.5" /> },
  ];

  return (
    <div className="flex min-h-screen flex-col">
      <div className="flex h-1 w-full">
        <div className="flex-1 bg-[#0b3c78]" />
        <div className="w-48 bg-[#dc2626]" />
      </div>

      <header className="border-b border-slate-200 bg-white px-5 py-3">
        <div className="mx-auto flex max-w-6xl flex-wrap items-center justify-between gap-3">
          <div className="flex items-center gap-3">
            <img src="./logo.svg" alt="N2FlowJS" className="h-8 w-8" />
            <div>
              <h1 className="text-base font-bold text-[#0b3c78]">nflow Studio</h1>
              <p className="font-mono text-[11px] text-slate-500">
                v{health?.version ?? "2.2.18"} • Pure C11 AI Gateway • Vite + React + TS + Tailwind
              </p>
            </div>
          </div>
          <div className="flex items-center gap-2">
            <span
              className={`rounded border px-2.5 py-1 text-[11px] font-bold ${
                health
                  ? "border-emerald-300 bg-emerald-50 text-emerald-700"
                  : "border-red-300 bg-red-50 text-red-700"
              }`}
            >
              {health ? "GATEWAY RUNNING" : "OFFLINE"}
            </span>
            <button
              onClick={() => void checkUpdate()}
              className="inline-flex items-center gap-1.5 rounded border border-slate-300 bg-white px-2.5 py-1 text-xs font-semibold text-slate-700 hover:bg-slate-50"
            >
              <Download className="h-3.5 w-3.5" /> Check Update
            </button>
            <button
              onClick={() => void refreshAll()}
              className="inline-flex items-center gap-1.5 rounded border border-slate-300 bg-white px-2.5 py-1 text-xs font-semibold text-slate-700 hover:bg-slate-50"
            >
              <RefreshCw className="h-3.5 w-3.5" /> Refresh
            </button>
            <button
              onClick={() => setDark((d) => !d)}
              className="inline-flex items-center justify-center rounded border border-slate-300 bg-white p-1.5 text-slate-700 hover:bg-slate-50"
              title="Toggle theme"
            >
              {dark ? <Sun className="h-3.5 w-3.5" /> : <Moon className="h-3.5 w-3.5" />}
            </button>
          </div>
        </div>
      </header>

      <nav className="border-b border-slate-200 bg-white px-5 py-2">
        <div className="mx-auto flex max-w-6xl flex-wrap gap-2">
          {tabs.map((t) => (
            <button
              key={t.id}
              onClick={() => setTab(t.id)}
              className={`inline-flex items-center gap-1.5 rounded border px-3 py-1.5 text-xs font-semibold transition ${
                tab === t.id
                  ? "border-[#0b3c78] bg-[#0b3c78] text-white"
                  : "border-slate-200 bg-white text-slate-700 hover:bg-slate-50"
              }`}
            >
              {t.icon}
              {t.label}
            </button>
          ))}
        </div>
      </nav>

      <main className="mx-auto w-full max-w-6xl flex-1 space-y-5 px-5 py-5">
        {updateInfo && (
          <div className="flex flex-wrap items-center justify-between gap-2 rounded border border-sky-300 bg-sky-50 px-4 py-2.5 text-xs text-slate-800">
            <span className="inline-flex items-center gap-2 font-semibold">
              <CheckCircle2 className="h-4 w-4 text-[#0b3c78]" />
              {updateInfo.update_available
                ? `Update available: v${updateInfo.current} → v${updateInfo.latest}`
                : `Up to date (v${updateInfo.current})`}
            </span>
            <div className="flex flex-wrap items-center gap-2">
              {updateInfo.update_available && (
                <button
                  onClick={() => void installUpdate()}
                  className="rounded bg-emerald-600 px-3 py-1 font-semibold text-white hover:bg-emerald-700"
                >
                  Install Update (SHA-256)
                </button>
              )}
              <a
                href={updateInfo.url}
                target="_blank"
                rel="noreferrer"
                className="rounded bg-[#0b3c78] px-3 py-1 font-semibold text-white"
              >
                Open Release
              </a>
            </div>
          </div>
        )}

        {tab === "overview" && (
          <div className="space-y-4">
            <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-4">
              <KpiCard label="TOTAL REQUESTS" value={String(stats?.total_requests ?? 0)} sub={`rate_limited: ${stats?.rate_limited ?? 0}`} />
              <KpiCard
                label="CACHE HIT RATE"
                value={`${((stats?.cache_hit_rate ?? 0) * 100).toFixed(1)}%`}
                sub={`exact: ${stats?.cache_hits_exact ?? 0} • sem: ${stats?.cache_hits_semantic ?? 0}`}
              />
              <KpiCard
                label="AVG / P95 LATENCY"
                value={`${(stats?.avg_latency_ms ?? 0).toFixed(1)} ms`}
                sub={`p95: ${(stats?.p95_latency_ms ?? 0).toFixed(1)} ms`}
              />
              <KpiCard
                label="DAILY SPEND / BUDGET"
                value={`$${(stats?.daily_spend_usd ?? 0).toFixed(3)}`}
                sub={`budget: $${(stats?.daily_budget_usd ?? 0).toFixed(2)}`}
              />
            </div>

            <div className="rounded border border-l-4 border-slate-200 border-l-[#0b3c78] bg-white p-4">
              <div className="mb-3 flex items-center justify-between">
                <h2 className="text-xs font-bold uppercase tracking-wide text-slate-600">Gateway Readiness</h2>
                <button
                  onClick={() => void apiFetch(baseUrl, "/api/cache/clear", { method: "POST", body: "{}" }, apiKey).then(refreshAll)}
                  className="rounded border border-slate-300 px-2.5 py-1 text-xs font-semibold hover:bg-slate-50"
                >
                  Clear Exact Cache
                </button>
              </div>
              <pre className="overflow-x-auto rounded bg-slate-50 p-3 font-mono text-xs">{JSON.stringify({ health, stats }, null, 2)}</pre>
            </div>
          </div>
        )}

        {tab === "providers" && (
          <div className="space-y-4">
            <div className="flex flex-wrap items-center justify-between gap-2 rounded border border-l-4 border-slate-200 border-l-[#0b3c78] bg-white p-4">
              <h2 className="text-xs font-bold uppercase tracking-wide text-slate-600">
                Upstream Providers ({providers.length})
              </h2>
              <button
                onClick={() =>
                  void apiFetch(baseUrl, "/api/providers/health", undefined, apiKey).then((r) =>
                    setProbeOut(JSON.stringify(r, null, 2))
                  )
                }
                className="rounded border border-slate-300 px-3 py-1 text-xs font-semibold hover:bg-slate-50"
              >
                Probe Health
              </button>
            </div>
            {probeOut && (
              <pre className="max-h-48 overflow-auto rounded border border-slate-200 bg-slate-50 p-3 font-mono text-xs">
                {probeOut}
              </pre>
            )}
            <div className="space-y-3">
              {providers.map((p) => (
                <div
                  key={p.name}
                  className="flex flex-wrap items-center justify-between gap-3 rounded border border-l-4 border-slate-200 border-l-[#0b3c78] bg-white p-4"
                >
                  <div>
                    <div className="font-mono text-sm font-bold text-[#0b3c78]">
                      {p.name} {p.is_default && <span className="ml-1 rounded bg-sky-50 px-1.5 py-0.5 text-[10px]">DEFAULT</span>}
                    </div>
                    <div className="font-mono text-xs text-slate-500">
                      {p.host}:{p.port}{p.base_path} • reqs={p.req_count} • errs={p.err_count}
                    </div>
                  </div>
                  <div className="flex items-center gap-2">
                    <span
                      className={`rounded px-2 py-0.5 text-[11px] font-bold ${
                        p.circuit_open ? "bg-red-100 text-red-700" : "bg-emerald-50 text-emerald-700"
                      }`}
                    >
                      {p.circuit_open ? "CIRCUIT OPEN" : "CLOSED"}
                    </span>
                    {p.circuit_open && (
                      <button
                        onClick={() => void resetCircuit(p.name)}
                        className="rounded bg-[#0b3c78] px-2.5 py-1 text-xs font-semibold text-white"
                      >
                        Reset CB
                      </button>
                    )}
                    <button
                      onClick={() =>
                        void apiFetch(baseUrl, `/api/providers/${encodeURIComponent(p.name)}`, { method: "DELETE" }, apiKey).then(refreshAll)
                      }
                      className="rounded border border-red-200 px-2 py-1 text-xs font-semibold text-red-600 hover:bg-red-50"
                      title="Delete provider"
                    >
                      Delete
                    </button>
                  </div>
                </div>
              ))}
            </div>
            <div className="space-y-3 rounded border border-l-4 border-slate-200 border-l-[#0b3c78] bg-white p-4">
              <h3 className="text-xs font-bold uppercase tracking-wide text-slate-600">Add Provider</h3>
              <div className="grid gap-2 sm:grid-cols-2 lg:grid-cols-4">
                <input value={provName} onChange={(e) => setProvName(e.target.value)} placeholder="Name (e.g. ollama)" className="rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs" />
                <input value={provPrefix} onChange={(e) => setProvPrefix(e.target.value)} placeholder="Prefix (e.g. qwen-)" className="rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs" />
                <input value={provUrl} onChange={(e) => setProvUrl(e.target.value)} placeholder="http://127.0.0.1:11434/v1" className="rounded border border-slate-300 bg-slate-50 px-3 py-1.5 font-mono text-xs" />
                <input value={provKey} onChange={(e) => setProvKey(e.target.value)} placeholder="API key (optional)" type="password" className="rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs" />
              </div>
              <button
                onClick={() => {
                  if (!provName.trim() || !provUrl.trim()) return;
                  void apiFetch(
                    baseUrl,
                    "/api/providers",
                    {
                      method: "POST",
                      body: JSON.stringify({ name: provName.trim(), model_prefix: provPrefix.trim(), url: provUrl.trim(), api_key: provKey }),
                    },
                    apiKey
                  ).then(() => {
                    setProvName("");
                    setProvPrefix("");
                    setProvKey("");
                    return refreshAll();
                  });
                }}
                className="rounded bg-[#0b3c78] px-3 py-1.5 text-xs font-semibold text-white"
              >
                Add Provider
              </button>
            </div>
          </div>
        )}

        {tab === "traces" && (
          <div className="space-y-4">
            <div className="flex flex-wrap gap-2 rounded border border-l-4 border-slate-200 border-l-[#0b3c78] bg-white p-4">
              <input
                value={traceFilter}
                onChange={(e) => setTraceFilter(e.target.value)}
                placeholder="Filter traces (model, provider, status, HIT)..."
                className="min-w-48 flex-1 rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs"
              />
              <input
                value={traceQuery}
                onChange={(e) => setTraceQuery(e.target.value)}
                placeholder="BM25 trace search via nbase..."
                className="min-w-48 flex-1 rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs"
              />
              <button
                onClick={() => void searchTraces()}
                className="rounded bg-[#0b3c78] px-4 py-1.5 text-xs font-semibold text-white"
              >
                Search nbase
              </button>
              <a
                href={`${(baseUrl || "").replace(/\/+$/, "")}/api/traces/export`}
                download="nflow-traces.jsonl"
                className="inline-flex items-center rounded border border-slate-300 px-3 py-1.5 text-xs font-semibold text-slate-700 hover:bg-slate-50"
              >
                Export JSONL
              </a>
              <button
                onClick={() => {
                  setTraceResults(null);
                  void apiFetch(baseUrl, "/api/traces/clear", { method: "POST", body: "{}" }, apiKey).then(refreshAll);
                }}
                className="rounded border border-slate-300 px-3 py-1.5 text-xs font-semibold hover:bg-slate-50"
              >
                Clear
              </button>
            </div>
            {traceResults !== null ? (
              <div className="rounded border border-slate-200 bg-white p-4">
                <div className="mb-2 flex items-center justify-between">
                  <span className="text-xs font-bold uppercase text-slate-600">nbase BM25 Search Results</span>
                  <button onClick={() => setTraceResults(null)} className="text-xs font-semibold text-[#0b3c78]">
                    Back to table
                  </button>
                </div>
                <pre className="max-h-96 overflow-auto rounded bg-slate-50 p-3 font-mono text-xs">
                  {JSON.stringify(traceResults, null, 2)}
                </pre>
              </div>
            ) : (
              <div className="overflow-x-auto rounded border border-slate-200 bg-white">
                <table className="w-full text-left font-mono text-xs">
                  <thead className="border-b border-slate-200 bg-slate-50 text-[10px] uppercase text-slate-500">
                    <tr>
                      <th className="px-3 py-2">ID</th>
                      <th className="px-3 py-2">Model</th>
                      <th className="px-3 py-2">Provider</th>
                      <th className="px-3 py-2">Cache</th>
                      <th className="px-3 py-2">Status</th>
                      <th className="px-3 py-2">Latency</th>
                      <th className="px-3 py-2">Tokens</th>
                    </tr>
                  </thead>
                  <tbody>
                    {traces
                      .filter((tr) => !traceFilter.trim() || JSON.stringify(tr).toLowerCase().includes(traceFilter.trim().toLowerCase()))
                      .map((tr, i) => {
                        const st = Number(tr.status ?? 0);
                        const cacheStr = String(tr.cache ?? tr.cache_status ?? "-");
                        return (
                          <tr key={String(tr.id ?? i)} className="border-b border-slate-100 last:border-0 hover:bg-slate-50">
                            <td className="px-3 py-2 text-slate-500">#{String(tr.id ?? i + 1)}</td>
                            <td className="px-3 py-2 font-bold text-[#0b3c78]">{String(tr.model ?? "-")}</td>
                            <td className="px-3 py-2">{String(tr.provider ?? "-")}</td>
                            <td className="px-3 py-2">
                              <span className={`rounded px-1.5 py-0.5 text-[10px] font-bold ${cacheStr.includes("HIT") ? "bg-emerald-50 text-emerald-700" : "bg-slate-100 text-slate-600"}`}>
                                {cacheStr}
                              </span>
                            </td>
                            <td className="px-3 py-2">
                              <span className={`font-bold ${st >= 400 ? "text-red-600" : "text-emerald-700"}`}>
                                {st || "-"}
                              </span>
                            </td>
                            <td className="px-3 py-2">{typeof tr.latency_ms === "number" ? `${tr.latency_ms.toFixed(1)} ms` : "-"}</td>
                            <td className="px-3 py-2">{String(tr.total_tokens ?? tr.tokens ?? "-")}</td>
                          </tr>
                        );
                      })}
                    {traces.length === 0 && (
                      <tr>
                        <td colSpan={7} className="px-3 py-6 text-center text-slate-400">
                          No traces recorded yet.
                        </td>
                      </tr>
                    )}
                  </tbody>
                </table>
              </div>
            )}
          </div>
        )}

        {tab === "prompts" && (
          <div className="grid gap-4 lg:grid-cols-2">
            <div className="space-y-3 rounded border border-l-4 border-slate-200 border-l-[#0b3c78] bg-white p-4">
              <h2 className="text-xs font-bold uppercase tracking-wide text-slate-600">Prompt Registry</h2>
              <div className="flex flex-col gap-2">
                <input
                  value={newPromptName}
                  onChange={(e) => setNewPromptName(e.target.value)}
                  placeholder="Prompt name (e.g. code_review)"
                  className="rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs"
                />
                <textarea
                  value={newPromptSys}
                  onChange={(e) => setNewPromptSys(e.target.value)}
                  placeholder="System prompt..."
                  rows={3}
                  className="rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs"
                />
                <button
                  onClick={() => void savePrompt()}
                  className="rounded bg-[#0b3c78] px-3 py-1.5 text-xs font-semibold text-white"
                >
                  Save Prompt Version
                </button>
              </div>
              <div className="space-y-2 pt-2">
                {prompts.map((pr) => (
                  <div key={`${pr.name}-${pr.version}`} className="flex items-start justify-between gap-2 rounded border border-slate-200 bg-slate-50 p-2.5 text-xs">
                    <div>
                      <div className="font-mono font-bold text-[#0b3c78]">{pr.name} (v{pr.version})</div>
                      <div className="text-slate-600">{pr.system}</div>
                    </div>
                    <button onClick={() => void deletePrompt(pr.name)} className="text-red-600 hover:opacity-80" title="Delete">
                      <Trash2 className="h-3.5 w-3.5" />
                    </button>
                  </div>
                ))}
              </div>
            </div>

            <div className="space-y-3 rounded border border-l-4 border-slate-200 border-l-[#0b3c78] bg-white p-4">
              <h2 className="text-xs font-bold uppercase tracking-wide text-slate-600">Quick Eval Runner</h2>
              <input
                value={evalModel}
                onChange={(e) => setEvalModel(e.target.value)}
                placeholder="Model name"
                className="w-full rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs"
              />
              <textarea
                value={evalInput}
                onChange={(e) => setEvalInput(e.target.value)}
                rows={3}
                className="w-full rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs"
              />
              <button onClick={() => void runEval()} className="rounded bg-[#0b3c78] px-3 py-1.5 text-xs font-semibold text-white">
                Run Eval
              </button>
              {evalOut && <pre className="overflow-auto rounded bg-slate-50 p-3 font-mono text-xs">{evalOut}</pre>}
              <hr className="border-slate-200" />
              <h3 className="text-xs font-bold uppercase tracking-wide text-slate-600">A/B Model Compare</h3>
              <div className="grid grid-cols-2 gap-2">
                <input value={cmpA} onChange={(e) => setCmpA(e.target.value)} placeholder="Model A" className="rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs" />
                <input value={cmpB} onChange={(e) => setCmpB(e.target.value)} placeholder="Model B" className="rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs" />
              </div>
              <input value={cmpInput} onChange={(e) => setCmpInput(e.target.value)} placeholder="Shared prompt input" className="w-full rounded border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs" />
              <button
                onClick={() =>
                  void apiFetch(
                    baseUrl,
                    "/api/evals/compare",
                    { method: "POST", body: JSON.stringify({ model_a: cmpA, model_b: cmpB, input: cmpInput }) },
                    apiKey
                  ).then((r) => setCmpOut(JSON.stringify(r, null, 2)))
                }
                className="rounded border border-[#0b3c78] px-3 py-1.5 text-xs font-semibold text-[#0b3c78] hover:bg-sky-50"
              >
                Compare A vs B
              </button>
              {cmpOut && <pre className="overflow-auto rounded bg-slate-50 p-3 font-mono text-xs">{cmpOut}</pre>}
            </div>
          </div>
        )}

        {tab === "settings" && (
          <div className="grid gap-4 lg:grid-cols-2">
            <div className="space-y-3 rounded border border-l-4 border-slate-200 border-l-[#0b3c78] bg-white p-4">
              <h2 className="text-xs font-bold uppercase tracking-wide text-slate-600">Gateway Connection</h2>
              <input
                value={baseUrl}
                onChange={(e) => {
                  setBaseUrl(e.target.value);
                  localStorage.setItem("nflow-url", e.target.value);
                }}
                placeholder="Base URL (blank = same origin / Vite proxy)"
                className="w-full rounded border border-slate-300 bg-slate-50 px-3 py-1.5 font-mono text-xs"
              />
              <input
                type="password"
                value={apiKey}
                onChange={(e) => {
                  setApiKey(e.target.value);
                  localStorage.setItem("nflow-key", e.target.value);
                }}
                placeholder="Optional Bearer API key"
                className="w-full rounded border border-slate-300 bg-slate-50 px-3 py-1.5 font-mono text-xs"
              />
              <pre className="overflow-auto rounded bg-slate-50 p-3 font-mono text-xs">{JSON.stringify(config, null, 2)}</pre>
            </div>

            <div className="space-y-3 rounded border border-l-4 border-slate-200 border-l-[#0b3c78] bg-white p-4">
              {(() => {
                const gwUrl = (baseUrl || "http://127.0.0.1:8787").replace(/\/+$/, "");
                const nfCmd = mcpWin ? "C:\\\\Program Files\\\\nflow\\\\bin\\\\nflow-mcp.exe" : "nflow-mcp";
                const nbCmd = mcpWin ? "C:\\\\Users\\\\<user>\\\\AppData\\\\Local\\\\nbase\\\\bin\\\\nbase-mcp.exe" : "nbase-mcp";
                const fileHint =
                  mcpAgent === "vscode" ? ".mcp.json"
                  : mcpAgent === "antigravity" ? "~/.gemini/antigravity/mcp_config.json"
                  : mcpAgent === "codex" ? "~/.codex/config.toml"
                  : mcpAgent === "opencode" ? "~/.config/opencode/opencode.jsonc"
                  : "~/.claude.json | .cursor/mcp.json";
                const snippet =
                  mcpAgent === "vscode"
                    ? `{\n  "servers": {\n    "nflow": {\n      "type": "stdio",\n      "command": "${nfCmd}",\n      "args": ["--url", "${gwUrl}"],\n      "env": {}\n    },\n    "nbase": {\n      "type": "stdio",\n      "command": "${nbCmd}",\n      "args": ["--url", "http://127.0.0.1:1307"],\n      "env": {}\n    }\n  }\n}`
                    : mcpAgent === "codex"
                    ? `[mcp_servers.nflow]\ncommand = "${nfCmd}"\nargs = ["--url", "${gwUrl}"]\n\n[mcp_servers.nbase]\ncommand = "${nbCmd}"\nargs = ["--url", "http://127.0.0.1:1307"]`
                    : mcpAgent === "opencode"
                    ? `{\n  "mcp": {\n    "nflow": { "type": "local", "command": ["${nfCmd}", "--url", "${gwUrl}"] },\n    "nbase": { "type": "local", "command": ["${nbCmd}", "--url", "http://127.0.0.1:1307"] }\n  }\n}`
                    : `{\n  "mcpServers": {\n    "nflow": {\n      "command": "${nfCmd}",\n      "args": ["--url", "${gwUrl}"]\n    },\n    "nbase": {\n      "command": "${nbCmd}",\n      "args": ["--url", "http://127.0.0.1:1307"]\n    }\n  }\n}`;
                return (
                  <>
                    <div className="flex flex-wrap items-center justify-between gap-2">
                      <h2 className="inline-flex items-center gap-1.5 text-xs font-bold uppercase tracking-wide text-slate-600">
                        <Layers className="h-3.5 w-3.5" /> Agent Memory & MCP Setup
                      </h2>
                      <div className="flex flex-wrap items-center gap-1.5">
                        <button
                          onClick={async () => {
                            try {
                              const r = await fetch(`${gwUrl}/api/admin/mcp/install`, {
                                method: "POST",
                                headers: { "Content-Type": "application/json" },
                                body: JSON.stringify({ agent: mcpAgent, url: gwUrl }),
                              });
                              const d = await r.json();
                              setStatus(d.message || (r.ok ? `Installed ${mcpAgent}!` : "Install failed."));
                            } catch (e) {
                              setStatus(String(e));
                            }
                          }}
                          className="rounded bg-[#0b3c78] px-2.5 py-1 text-[11px] font-bold text-white"
                        >
                          Apply & Install
                        </button>
                        <button
                          onClick={async () => {
                            try {
                              const r = await fetch(`${gwUrl}/api/admin/mcp/install`, {
                                method: "POST",
                                headers: { "Content-Type": "application/json" },
                                body: JSON.stringify({ agent: "all", url: gwUrl }),
                              });
                              const d = await r.json();
                              const okN = Array.isArray(d.results) ? d.results.filter((x: { ok?: boolean }) => x.ok).length : 0;
                              setStatus(`Installed nflow MCP into ${okN}/6 coding agents (.bak saved).`);
                            } catch (e) {
                              setStatus(String(e));
                            }
                          }}
                          className="rounded border border-[#0b3c78] bg-white px-2 py-1 text-[11px] font-bold text-[#0b3c78]"
                        >
                          Install All
                        </button>
                        <button
                          onClick={() => setMcpWin((w) => !w)}
                          className="rounded border border-slate-300 bg-white px-2 py-1 text-[11px] font-semibold text-slate-700"
                        >
                          {mcpWin ? "Windows Path" : "Linux / PATH"}
                        </button>
                        <button
                          onClick={() => {
                            void navigator.clipboard?.writeText(snippet);
                            setStatus(`Copied ${mcpAgent} Agent Memory config!`);
                          }}
                          className="rounded border border-slate-300 bg-white px-2.5 py-1 text-[11px] font-semibold text-slate-700"
                        >
                          Copy
                        </button>
                      </div>
                    </div>
                    <div className="flex flex-wrap gap-1.5">
                      {(["vscode", "antigravity", "claude", "codex", "opencode"] as const).map((id) => (
                        <button
                          key={id}
                          onClick={() => setMcpAgent(id)}
                          className={`rounded border px-2 py-1 text-[11px] font-semibold ${
                            mcpAgent === id ? "border-[#0b3c78] bg-[#0b3c78] text-white" : "border-slate-200 bg-white text-slate-700"
                          }`}
                        >
                          {id === "vscode" ? "VS Code Copilot" : id === "antigravity" ? "Antigravity" : id === "claude" ? "Claude/Cursor" : id === "codex" ? "Codex" : "OpenCode"}
                        </button>
                      ))}
                    </div>
                    <p className="font-mono text-[11px] text-slate-500">File: {fileHint}</p>
                    <pre className="overflow-auto rounded bg-slate-50 p-3 font-mono text-xs">{snippet}</pre>
                  </>
                );
              })()}
            </div>
          </div>
        )}
      </main>

      <footer className="border-t border-slate-200 bg-white px-5 py-2 text-[11px] text-slate-500">
        <div className="mx-auto flex max-w-6xl items-center justify-between">
          <span>{status}</span>
          <span>nflow v{health?.version ?? "2.2.18"} • N2FlowJS</span>
        </div>
      </footer>
    </div>
  );
}

function KpiCard({ label, value, sub }: { label: string; value: string; sub: string }) {
  return (
    <div className="rounded border border-l-4 border-slate-200 border-l-[#0b3c78] bg-white p-4">
      <div className="text-[10px] font-bold tracking-wider text-slate-500">{label}</div>
      <div className="mt-1 font-mono text-2xl font-bold text-slate-900">{value}</div>
      <div className="mt-0.5 text-[11px] text-slate-500">{sub}</div>
    </div>
  );
}
