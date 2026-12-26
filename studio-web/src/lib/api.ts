export interface HealthFull {
  status: string;
  version: string;
  providers: number;
  open_circuits: number;
  semantic_cache: boolean;
  nbase_reachable: boolean;
  sqlite_enabled: boolean;
}

export interface StatsData {
  version: string;
  uptime_sec: number;
  total_requests: number;
  cache_hits_exact: number;
  cache_hits_semantic: number;
  cache_misses: number;
  cache_hit_rate: number;
  upstream_errors: number;
  rate_limited: number;
  total_prompt_tokens: number;
  total_completion_tokens: number;
  total_cost_usd: number;
  daily_spend_usd: number;
  daily_budget_usd: number;
  avg_latency_ms: number;
  min_latency_ms: number;
  max_latency_ms: number;
  p95_latency_ms: number;
  cache_entries: number;
  trace_count: number;
  semantic_cache_enabled: boolean;
  pii_redact_enabled: boolean;
  sqlite_enabled: boolean;
}

export interface ProviderItem {
  name: string;
  model_prefix: string;
  host: string;
  port: number;
  base_path: string;
  api_key_masked: string;
  is_default: boolean;
  req_count: number;
  err_count: number;
  circuit_open: boolean;
}

export interface PromptItem {
  name: string;
  version: number;
  system: string;
  user_template: string;
  created_at_ms: number;
}

export interface ConfigData {
  listen_port: number;
  bind_host: string;
  nbase_host: string;
  nbase_port: number;
  embed_model: string;
  enable_exact_cache: boolean;
  enable_semantic_cache: boolean;
  semantic_threshold: number;
  cache_ttl_sec: number;
  cache_max_entries: number;
}

export interface UpdateInfo {
  current: string;
  latest: string;
  tag: string;
  update_available: boolean;
  url: string;
  asset_linux: string;
  asset_windows: string;
}

export async function apiFetch<T>(
  baseUrl: string,
  path: string,
  options?: RequestInit,
  apiKey?: string
): Promise<T> {
  const headers: Record<string, string> = {
    "Content-Type": "application/json",
    ...(options?.headers as Record<string, string> | undefined),
  };
  if (apiKey) headers["Authorization"] = `Bearer ${apiKey}`;
  const res = await fetch(`${baseUrl.replace(/\/$/, "")}${path}`, {
    ...options,
    headers,
  });
  const text = await res.text();
  if (!res.ok) throw new Error(text || `HTTP ${res.status}`);
  return text ? (JSON.parse(text) as T) : ({} as T);
}
