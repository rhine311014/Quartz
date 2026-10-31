#pragma once
// 20261020 ZJH Q15e-P3（设计 docs/superpowers/specs/2026-10-20-quartz-q15e-rest-design.md R9，取舍 E-h）：REST 插件嵌着的两份文字——内置网页（单页 HTML、原生 JS、不引外部库）与 Quartz 自己的 OpenAPI 3.1。
// MSVC 单个字面量上限约 16 KB：分成几段相邻的原始字符串字面量拼（编译期接成一个）

namespace quartz::restassets {

// 20261020 ZJH 内置网页：状态与动作按钮、配方（准备 / 卸载）、最近结果、错误；会话号变了整页重取
inline const char* webAppHtml() {
    // 20261031 ZJH 返回整页 HTML 文本（原始字符串，内容原样发给浏览器）
    return R"QZ(<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Quartz REST</title>
<style>
:root{--bg:#f6f7f9;--fg:#1d2330;--muted:#6b7280;--card:#fff;--line:#e3e6eb;--accent:#1f6feb;--ok:#1a7f37;--bad:#cf222e}
@media (prefers-color-scheme:dark){:root{--bg:#14171c;--fg:#e6e8eb;--muted:#9aa3ae;--card:#1c2027;--line:#2c323b;--accent:#4c8dff;--ok:#3fb950;--bad:#f85149}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:14px/1.5 system-ui,"Microsoft YaHei",sans-serif}
header{display:flex;gap:12px;align-items:baseline;padding:12px 16px;border-bottom:1px solid var(--line);background:var(--card)}
header{flex-wrap:wrap}header h1{font-size:16px;margin:0;white-space:nowrap}header .sess{color:var(--muted);font-size:12px;overflow-wrap:anywhere;min-width:0}header a{margin-left:auto;color:var(--accent);white-space:nowrap}
main{display:grid;gap:12px;padding:12px 16px;grid-template-columns:minmax(280px,1fr) 2fr}
section{background:var(--card);border:1px solid var(--line);border-radius:6px;padding:12px;min-width:0}
h2{font-size:14px;margin:0 0 8px}.state{font-size:22px;font-weight:600}.muted{color:var(--muted)}
.btns{display:flex;flex-wrap:wrap;gap:6px;margin-top:10px}
button{font:inherit;padding:4px 10px;border:1px solid var(--line);border-radius:4px;background:var(--bg);color:var(--fg);cursor:pointer}
button:disabled{opacity:.4;cursor:default}button.primary{border-color:var(--accent)}
table{width:100%;border-collapse:collapse;font-size:13px}th,td{text-align:left;padding:4px 6px;border-bottom:1px solid var(--line);vertical-align:top}
th{color:var(--muted);font-weight:500}.ok{color:var(--ok)}.bad{color:var(--bad)}#msg{min-height:20px;margin-top:8px}
.wide{grid-column:1 / -1}.scroll{max-height:360px;overflow:auto}
@media (max-width:760px){main{grid-template-columns:1fr}}
</style></head><body>
<header><h1>Quartz REST</h1><span class="sess" id="sess"></span><a href="/api/v1/openapi.json" target="_blank">API 文档</a></header>
<main>
<section><h2>状态</h2><div class="state" id="state">—</div>
<div class="muted">准备着的配方：<span id="prep">—</span>　运行中的作业：<span id="job">—</span></div>
<div class="btns">
<button data-act="SelectModeAutomatic">自动模式</button><button data-act="StartSingleJob" class="primary">单次运行</button>
<button data-act="StartContinuous" class="primary">连续运行</button><button data-act="Stop">停止</button><button data-act="Abort">中止</button>
<button data-act="Halt">停机</button><button data-act="Reset">复位</button></div><div id="msg" class="muted"></div></section>
<section><h2>配方</h2><div class="scroll"><table><thead><tr><th>号</th><th>名字</th><th>准备</th><th></th></tr></thead><tbody id="recipes"></tbody></table></div></section>
<section class="wide"><h2>最近结果</h2><div class="scroll"><table><thead><tr><th>结果号</th><th>作业</th><th>配方</th><th>状态</th><th>时间</th><th>值</th></tr></thead><tbody id="results"></tbody></table></div></section>
<section class="wide"><h2>错误</h2><div class="scroll"><table><thead><tr><th>号</th><th>码</th><th>来源</th><th>动作</th><th>原因</th></tr></thead><tbody id="errors"></tbody></table></div></section>
</main>
)QZ"
           R"QZ(<script>
"use strict";
const api = p => "/api/v1" + p;
let session = null, sm = null;
// 各状态下能发的动作（照状态机：执行中只能停；准备之后才能开跑；接管时都不行）
const allowed = {
  Preoperational: ["SelectModeAutomatic"],
  Initialized: ["Halt", "Reset"],
  Ready: ["StartSingleJob", "StartContinuous", "Halt", "Reset"],
  SingleExecution: ["Stop", "Abort", "Halt", "Reset"],
  ContinuousExecution: ["Stop", "Abort", "Halt", "Reset"],
  Halted: ["Reset"],
  Error: ["Halt", "Reset"],
  FrontendAccess: []
};
const stateText = {Preoperational: "启动中", Initialized: "已初始化", Ready: "就绪", SingleExecution: "单次运行中", ContinuousExecution: "连续运行中", Halted: "已停机", Error: "出错", FrontendAccess: "界面接管中"};
async function get(path) {
  const r = await fetch(api(path), {cache: "no-store"});
  const s = r.headers.get("x-event-session-id");
  if (s && s !== session) { session = s; document.getElementById("sess").textContent = "会话 " + s; }
  if (!r.ok) throw new Error((await r.json()).message || r.status);
  return r.json();
}
function cell(tr, text, cls) { const td = document.createElement("td"); td.textContent = text; if (cls) td.className = cls; tr.appendChild(td); return td; }
function say(text, cls) { const m = document.getElementById("msg"); m.textContent = text; m.className = cls || "muted"; }
async function send(path, body) {
  try {
    const r = await fetch(api(path), {method: "POST", headers: {"Content-Type": "application/json"}, body: JSON.stringify(body)});
    const j = await r.json();
    if (!r.ok) { say("没发出去：" + j.message, "bad"); return; }
    say("已发出（动作 " + j.action_id + "），等结论…");
    const sessionAtSend = session;   // 发动作时的会话：插件重起了动作号就对不上了
    for (let k = 0; k < 100; ++k) {
      if (session !== sessionAtSend) { say("插件重起了：动作 " + j.action_id + " 的结论查不到", "bad"); return; }
      const st = await get("/state_machine/actions/" + j.action_id + "/status");
      if (st.status !== "Pending") {
        if (st.status === "Succeeded") say("动作 " + j.action_id + " 做成了" + (j.job_id != null ? "（作业 " + j.job_id + "）" : ""), "ok");
        else say("动作 " + j.action_id + " 没做成：" + (st.errors.length ? st.errors[st.errors.length - 1].message : "未知原因"), "bad");
        return;
      }
      await new Promise(f => setTimeout(f, 200));
    }
    say("动作 " + j.action_id + " 还没有结论");
  } catch (e) { say("出错：" + e.message, "bad"); }
}
document.querySelectorAll("button[data-act]").forEach(b => b.addEventListener("click", () => {
  if (!sm) return;   // 还没取到状态
  const a = b.dataset.act;
  if (a === "StartSingleJob" || a === "StartContinuous") send("/recipes/actions", {action: a, recipe_id: sm.prepared_recipes[0], parameters: []});
  else send("/state_machine/actions", {action: a});
}));
async function pollState() {
  try {
    sm = await get("/state_machine");
    document.getElementById("state").textContent = (stateText[sm.state] || sm.state) + "（" + sm.state + "）";
    document.getElementById("prep").textContent = sm.prepared_recipes.length ? sm.prepared_recipes.join(", ") : "无";
    document.getElementById("job").textContent = sm.running_job == null ? "无" : sm.running_job;
    const ok = allowed[sm.state] || [];
    document.querySelectorAll("button[data-act]").forEach(b => {
      const a = b.dataset.act;
      b.disabled = !ok.includes(a) || ((a === "StartSingleJob" || a === "StartContinuous") && !sm.prepared_recipes.length);
    });
    // 配方行的准备 / 卸载跟着状态马上变（配方表 3 s 才刷一次）
    document.querySelectorAll("#recipes button").forEach(b => { b.disabled = !(sm.state === "Initialized" || sm.state === "Ready"); });
  } catch (e) { document.getElementById("state").textContent = "连不上（" + e.message + "）"; }
}
async function pollRecipes() {
  try {
    const list = await get("/recipes"), tb = document.getElementById("recipes");
    tb.replaceChildren();
    for (const r of list) {
      const tr = document.createElement("tr");
      cell(tr, r.recipe_id); cell(tr, r.description); cell(tr, r.is_prepared ? "是" : "", r.is_prepared ? "ok" : "");
      const b = document.createElement("button");
      b.textContent = r.is_prepared ? "卸载" : "准备";
      b.disabled = !sm || !(sm.state === "Initialized" || sm.state === "Ready");
      b.onclick = () => send("/recipes/actions", {action: r.is_prepared ? "UnprepareRecipe" : "PrepareRecipe", recipe_id: r.recipe_id});
      cell(tr, "").appendChild(b);
      tb.appendChild(tr);
    }
  } catch (e) {}
}
async function pollResults() {
  try {
    const list = await get("/results?limit=50"), tb = document.getElementById("results");
    tb.replaceChildren();
    for (const r of list) {
      const tr = document.createElement("tr");
      cell(tr, r.result_id); cell(tr, r.job_id); cell(tr, r.recipe_id);
      cell(tr, r.result_state, r.result_state === "Completed" ? "ok" : "bad");
      cell(tr, new Date(r.creation_date_rfc3339).toLocaleTimeString());
      cell(tr, Object.entries(r.content).map(([k, v]) => k + " = " + JSON.stringify(v)).join("；"));
      tb.appendChild(tr);
    }
  } catch (e) {}
}
async function pollErrors() {
  try {
    const list = await get("/errors?limit=20"), tb = document.getElementById("errors");
    tb.replaceChildren();
    for (const r of list) {
      const tr = document.createElement("tr");
      cell(tr, r.error_id); cell(tr, "0x" + r.code.toString(16).toUpperCase()); cell(tr, r.component); cell(tr, r.cause || ""); cell(tr, r.message, "bad");
      tb.appendChild(tr);
    }
  } catch (e) {}
}
pollState().then(() => { pollRecipes(); pollResults(); pollErrors(); });
setInterval(pollState, 500); setInterval(pollRecipes, 3000); setInterval(pollResults, 1000); setInterval(pollErrors, 2000);
</script></body></html>
)QZ";
}

// 20261020 ZJH Quartz REST API 的 OpenAPI 3.1（只列实现了的；路径与字段名照 MERLIC 的 v1.2.0）。Q15e 评审 B-I3：原来手写 YAML 不合法（流式映射里的逗号切断 summary、应答缺 description）——
// 改成由字典生成的紧凑 JSON（JSON 也是合法 YAML 1.2：/api/v1/openapi.json 与 openapi.yaml 发同一份），用例整份解析做结构断言。
// **不要手改**：改 scripts/gen_rest_openapi.py 里的字典再跑一遍（Q15f 起）
inline const char* openApiJson() {
    // 20261031 ZJH 返回 OpenAPI 规格的紧凑 JSON，由几段相邻原始字符串在编译期拼成一份
    return R"QZ({"openapi":"3.1.0","info":{"title":"Quartz REST communication plug-in","version":"1.0.0","description":"Paths, field names, pagination and error bodies follow the MERLIC REST plug-in (v1.2.0). Every response carries x-event-session-id (UUID v4); it changes whenever the plug-in instance restarts and all stores are emptied. Differences are listed in docs/通讯插件-REST.md section 7."},"servers":[{"url":"/api/v1"}],"paths":{"/state_machine":{"get":{"summary":"Current state, prepared recipes and running job (read from the vision system when requested)","responses":{"200":{"description":"The current status","content":{"application/json":{"schema":{"$ref":"#/components/schemas/StateMachineInfo"}}}},"400":{"$ref":"#/components/responses/ApiError"},"503":{"$ref":"#/components/responses/ApiError"}}}},"/state_machine/actions":{"post":{"summary":"Send Halt, Stop, Reset, Abort or SelectModeAutomatic","requestBody":{"required":true,"content":{"application/json":{"schema":{"$ref":"#/components/schemas/SystemActionRequestBody"}}}},"responses":{"200":{"description":"The action was queued","content":{"application/json":{"schema":{"$ref":"#/components/schemas/SystemAction"}}}},"400":{"$ref":"#/components/responses/ApiError"},"403":{"$ref":"#/components/responses/ApiError"},"503":{"$ref":"#/components/responses/ApiError"}}}},"/state_machine/actions/{action_id}/status":{"get":{"summary":"Status of an action","responses":{"200":{"description":"The action status","content":{"application/json":{"schema":{"$ref":"#/components/schemas/ActionStatus"}}}},"400":{"$ref":"#/components/responses/ApiError"},"404":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"name":"action_id","in":"path","required":true,"schema":{"type":"integer","minimum":0}}]}},"/recipes":{"get":{"summary":"Available recipes","responses":{"200":{"description":"The recipe list","content":{"application/json":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/Recipe"}}}}},"400":{"$ref":"#/components/responses/ApiError"},"503":{"$ref":"#/components/responses/ApiError"}}}},"/recipes/actions":{"post":{"summary":"Send PrepareRecipe, UnprepareRecipe, StartSingleJob or StartContinuous for a recipe","description":"A start action answers once the vision system has run it (at most the configured wait, 3 s by default) so that job_id can be filled; otherwise job_id is null. The recipe_id of UnprepareRecipe and of the start actions must be the prepared recipe when the action runs.","requestBody":{"required":true,"content":{"application/json":{"schema":{"$ref":"#/components/schemas/RecipeActionRequestBody"}}}},"responses":{"200":{"description":"The action was queued (start actions: and ran or timed out)","content":{"application/json":{"schema":{"$ref":"#/components/schemas/RecipeAction"}}}},"400":{"$ref":"#/components/responses/ApiError"},"403":{"$ref":"#/components/responses/ApiError"},"503":{"$ref":"#/components/responses/ApiError"}}}},"/recipes/actions/{action_id}/status":{"get":{"summary":"Status of an action (same store as /state_machine/actions)","responses":{"200":{"description":"The action status","content":{"application/json":{"schema":{"$ref":"#/components/schemas/ActionStatus"}}}},"400":{"$ref":"#/components/responses/ApiError"},"404":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"name":"action_id","in":"path","required":true,"schema":{"type":"integer","minimum":0}}]}},"/recipes/{recipe_id}/jobs":{"get":{"summary":"Jobs of a recipe","responses":{"200":{"description":"Matching jobs","content":{"application/json":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/Job"}}}}},"400":{"$ref":"#/components/responses/ApiError"},"404":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"name":"recipe_id","in":"path","required":true,"schema":{"type":"integer","minimum":0}},{"$ref":"#/components/parameters/Limit"},{"$ref":"#/components/parameters/After"},{"$ref":"#/components/parameters/Before"},{"$ref":"#/components/parameters/Direction"}]}},"/recipes/{recipe_id}/results":{"get":{"summary":"Results of a recipe","responses":{"200":{"description":"Matching results","content":{"application/json":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/VisionResult"}}}}},"400":{"$ref":"#/components/responses/ApiError"},"404":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"name":"recipe_id","in":"path","required":true,"schema":{"type":"integer","minimum":0}},{"$ref":"#/components/parameters/Limit"},{"$ref":"#/components/parameters/After"},{"$ref":"#/components/parameters/Before"},{"$ref":"#/components/parameters/Direction"}]}},"/jobs":{"get":{"summary":"Jobs started since the plug-in started","responses":{"200":{"description":"Matching jobs","content":{"application/json":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/Job"}}}}},"400":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"$ref":"#/components/parameters/Limit"},{"$ref":"#/components/parameters/After"},{"$ref":"#/components/parameters/Before"},{"$ref":"#/components/parameters/Direction"}]}},"/jobs/{job_id}":{"get":{"summary":"One job","responses":{"200":{"description":"The job","content":{"application/json":{"schema":{"$ref":"#/components/schemas/Job"}}}},"400":{"$ref":"#/components/responses/ApiError"},"404":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"name":"job_id","in":"path","required":true,"schema":{"type":"integer","minimum":0}}]}},"/jobs/{job_id}/results":{"get":{"summary":"Results of a job","responses":{"200":{"description":"Matching results","content":{"application/json":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/VisionResult"}}}}},"400":{"$ref":"#/components/responses/ApiError"},"404":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"name":"job_id","in":"path","required":true,"schema":{"type":"integer","minimum":0}},{"$ref":"#/components/parameters/Limit"},{"$ref":"#/components/parameters/After"},{"$ref":"#/components/parameters/Before"},{"$ref":"#/components/parameters/Direction"}]}},"/events":{"get":{"summary":"Events","responses":{"200":{"description":"Matching events","content":{"application/json":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/Event"}}}}},"400":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"$ref":"#/components/parameters/Limit"},{"$ref":"#/components/parameters/After"},{"$ref":"#/components/parameters/Before"},{"$ref":"#/components/parameters/Direction"}]}},"/events/{event_id}":{"get":{"summary":"One event","responses":{"200":{"description":"The event","content":{"application/json":{"schema":{"$ref":"#/components/schemas/Event"}}}},"400":{"$ref":"#/components/responses/ApiError"},"404":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"name":"event_id","in":"path","required":true,"schema":{"type":"integer","minimum":0}}]}},"/results":{"get":{"summary":"Results received since the plug-in started","responses":{"200":{"description":"Matching results","content":{"application/json":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/VisionResult"}}}}},"400":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"$ref":"#/components/parameters/Limit"},{"$ref":"#/components/parameters/After"},{"$ref":"#/components/parameters/Before"},{"$ref":"#/components/parameters/Direction"}]}},"/results/{result_id}":{"get":{"summary":"One result","responses":{"200":{"description":"The result","content":{"application/json":{"schema":{"$ref":"#/components/schemas/VisionResult"}}}},"400":{"$ref":"#/components/responses/ApiError"},"404":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"name":"result_id","in":"path","required":true,"schema":{"type":"integer","minimum":0}}]}},"/errors":{"get":{"summary":"Errors","responses":{"200":{"description":"Matching errors","content":{"application/json":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/VisionError"}}}}},"400":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"$ref":"#/components/parameters/Limit"},{"$ref":"#/components/parameters/After"},{"$ref":"#/components/parameters/Before"},{"$ref":"#/components/parameters/Direction"}]}},"/errors/{error_id}":{"get":{"summary":"One error","responses":{"200":{"description":"The error","content":{"application/json":{"schema":{"$ref":"#/components/schemas/VisionError"}}}},"400":{"$ref":"#/components/responses/ApiError"},"404":{"$ref":"#/components/responses/ApiError"}},"parameters":[{"name":"error_id","in":"path","required":true,"schema":{"type":"integer","minimum":0}}]}}},"components":{"parameters":{"Limit":{"name":"limit","in":"query","required":true,"schema":{"type":"integer","minimum":1,"maximum":1000}},"After":{"name":"after","in":"query","description":"only ids greater than this","schema":{"type":"integer","minimum":0}},"Before":{"name":"before","in":"query","description":"only ids less than this","schema":{"type":"integer","minimum":0}},"Direction":{"name":"direction","in":"query","description":"which end limit is taken from and the order of the list (default new_to_old)","schema":{"type":"string","enum":["new_to_old","old_to_new"]}}},"responses":{"ApiError":{"description":"Error","content":{"application/json":{"schema":{"$ref":"#/components/schemas/ApiError"}}}}},"schemas":{"ApiError":{"type":"object","required":["kind","message"],"properties":{"kind":{"type":"string","enum":["NotFound","BadRequest","Generic"]},"message":{"type":"string"}}},"VisionState":{"type":"string","enum":["Preoperational","Initialized","Ready","SingleExecution","ContinuousExecution","Halted","Error","FrontendAccess"]},"StateMachineInfo":{"type":"object","required":["state","prepared_recipes","running_job"],"properties":{"state":{"$ref":"#/components/schemas/VisionState"},"prepared_recipes":{"type":"array","items":{"type":"integer","minimum":0},"description":"[0] while the line runs a recipe that is not in the recipe library"},"running_job":{"type":["integer","null"]}}},"SystemActionRequestBody":{"type":"object","required":["action"],"properties":{"action":{"type":"string","enum":["Halt","Stop","Reset","Abort","SelectModeAutomatic"]}}},"SystemAction":{"type":"object","required":["action_id"],"properties":{"action_id":{"type":"integer"}}},"RecipeActionRequestBody":{"type":"object","required":["action","recipe_id"],"properties":{"action":{"type":"string","enum":["PrepareRecipe","UnprepareRecipe","StartSingleJob","StartContinuous"]},"recipe_id":{"type":"integer","minimum":0,"maximum":2147483647},"parameters":{"type":["array","null"],"maxItems":0,"description":"iteration parameters are not supported yet: omit, null or []"},"meas_id":{"type":["string","null"]},"part_id":{"type":["string","null"]}}},"RecipeAction":{"type":"object","required":["action_id","job_id"],"properties":{"action_id":{"type":"integer"},"job_id":{"type":["integer","null"]}}},"ActionStatus":{"type":"object","required":["status","errors"],"properties":{"status":{"type":"string","enum":["Pending","Succeeded","Failed"]},"errors":{"type":"array","items":{"$ref":"#/components/schemas/VisionError"}}}},"VisionError":{"type":"object","required":["error_id","severity","component","code","cause","action_id","brief","message"],"properties":{"error_id":{"type":"integer"},"severity":{"type":"string","enum":["Warning","Error","Critical"]},"component":{"type":"string","enum":["VisionSystem","Communicator"]},"code":{"type":"integer","description":"0xSCNN: S = 1 critical, 2 error, 4 warning"},"cause":{"type":["string","null"],"enum":["SelectMode","PrepareRecipe","UnprepareRecipe","StartSingleJob","StartContinuous","Halt","Reset","Stop","Abort",null]},"action_id":{"type":["integer","null"]},"brief":{"type":"string"},"message":{"type":"string"}}},"Recipe":{"type":"object","required":["recipe_id","description","is_prepared","acquisition_sequence","inputs","outputs","output_data"],"properties":{"recipe_id":{"type":"integer","minimum":0},"descript)QZ"
           R"QZ(ion":{"type":"string"},"is_prepared":{"type":"boolean"},"acquisition_sequence":{"type":"null"},"inputs":{"type":"array","maxItems":0},"outputs":{"type":"array","maxItems":0},"output_data":{"type":"array","maxItems":0}}},"Job":{"type":"object","required":["job_id","recipe_id","status","job_type","parameters","meas_id","part_id"],"properties":{"job_id":{"type":"integer"},"recipe_id":{"type":"integer"},"status":{"type":"string","enum":["Executing","Finished"]},"job_type":{"type":"string","enum":["SingleJob","ContinuousJob"]},"parameters":{"type":"array","maxItems":0},"meas_id":{"type":["string","null"]},"part_id":{"type":["string","null"]}}},"VisionResult":{"type":"object","required":["result_id","recipe_id","job_id","result_state","meas_id","part_id","processing_times","creation_date_rfc3339","content","data_components"],"properties":{"result_id":{"type":"integer"},"recipe_id":{"type":"integer","description":"0 when the recipe is not in the recipe library"},"job_id":{"type":"integer"},"result_state":{"type":"string","enum":["Completed","Processing","Aborted","Failed"]},"meas_id":{"type":["string","null"]},"part_id":{"type":["string","null"]},"processing_times":{"oneOf":[{"type":"null"},{"$ref":"#/components/schemas/ProcessingTimes"}],"description":"null when the result has no frame (timeout)"},"creation_date_rfc3339":{"type":"string"},"content":{"type":"object","description":"name to value; invalid or empty values are omitted; multi-values are arrays","additionalProperties":{"oneOf":[{"type":"boolean"},{"type":"number"},{"type":"string"},{"type":"array"}]}},"data_components":{"type":"object","maxProperties":0}}},"ProcessingTimes":{"type":"object","required":["execution_start_date_rfc3339","execution_end_date_rfc3339","acquisition_duration_ms","processing_duration_ms"],"properties":{"execution_start_date_rfc3339":{"type":"string","description":"when the frame reached Quartz (UTC)"},"execution_end_date_rfc3339":{"type":"string","description":"when the result was produced (UTC)"},"acquisition_duration_ms":{"type":"number","minimum":0,"description":"time the frame waited for processing; exposure and transfer are not included"},"processing_duration_ms":{"type":"number","minimum":0,"description":"flow run time; summed over stations for a single job"}}},"Event":{"type":"object","required":["event_id","data","cause"],"properties":{"event_id":{"type":"integer"},"data":{"type":"object","required":["kind"],"description":"StateChanged {from, to, action_cause: null}; RecipePrepared / RecipeUnprepared {recipe_id}; JobStarted / Ready {job_id}; ResultReady {result_id}; Error {error_id}","properties":{"kind":{"type":"string","enum":["StateChanged","RecipePrepared","RecipeUnprepared","JobStarted","Ready","ResultReady","Error"]}}},"cause":{"type":"object","description":"always {action_id: null, origin: {kind: VisionSystem, origin_id: null}}"}}}}}})QZ";
}

}   // namespace quartz::restassets
