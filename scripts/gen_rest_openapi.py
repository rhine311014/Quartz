# -*- coding: utf-8 -*-
# 20261020 ZJH Quartz REST 插件的 OpenAPI 3.1 生成器（Q15e 评审 B-I3 起；Q15f 从临时目录挪进 scripts/，改接口就改这里的字典再跑一遍）：
# 用 Python 字典写规格，生成紧凑 JSON，切成 < 12 KB 的原始字符串段落（MSVC 单个字符串字面量有长度上限）写进 RestAssets.h 的 openApiJson()。
# JSON 也是合法的 YAML 1.2：同一份文字也作 /api/v1/openapi.yaml 发。用法（仓库根目录）：python -X utf8 scripts/gen_rest_openapi.py
# 改完跑 TestRestApi 的 OpenAPI 结构断言（整份解析、每个路径 / 引用都在）
import json
import re

P = 'src/12通讯插件/插件/REST/RestAssets.h'


def ref(name):
    return {'$ref': '#/components/schemas/' + name}


def ok(schema, desc):
    return {'description': desc, 'content': {'application/json': {'schema': schema}}}


ERR = {'$ref': '#/components/responses/ApiError'}


def errs(*codes):
    return {str(c): ERR for c in codes}


def arr(name):
    return {'type': 'array', 'items': ref(name)}


PAGE = [{'$ref': '#/components/parameters/' + n} for n in ('Limit', 'After', 'Before', 'Direction')]


def pid(name):
    return {'name': name, 'in': 'path', 'required': True, 'schema': {'type': 'integer', 'minimum': 0}}


def get(summary, resp, params=None, extra=(404,)):
    op = {'summary': summary, 'responses': dict({'200': resp}, **errs(400, *extra))}
    if params:
        op['parameters'] = params
    return {'get': op}


paths = {
    '/state_machine': get('Current state, prepared recipes and running job (read from the vision system when requested)', ok(ref('StateMachineInfo'), 'The current status'), extra=(503,)),
    '/state_machine/actions': {'post': {
        'summary': 'Send Halt, Stop, Reset, Abort or SelectModeAutomatic',
        'requestBody': {'required': True, 'content': {'application/json': {'schema': ref('SystemActionRequestBody')}}},
        'responses': dict({'200': ok(ref('SystemAction'), 'The action was queued')}, **errs(400, 403, 503))}},
    '/state_machine/actions/{action_id}/status': get('Status of an action', ok(ref('ActionStatus'), 'The action status'), [pid('action_id')]),
    '/recipes': get('Available recipes', ok(arr('Recipe'), 'The recipe list'), extra=(503,)),
    '/recipes/actions': {'post': {
        'summary': 'Send PrepareRecipe, UnprepareRecipe, StartSingleJob or StartContinuous for a recipe',
        'description': 'A start action answers once the vision system has run it (at most the configured wait, 3 s by default) so that job_id can be filled; otherwise job_id is null. '
                       'The recipe_id of UnprepareRecipe and of the start actions must be the prepared recipe when the action runs.',
        'requestBody': {'required': True, 'content': {'application/json': {'schema': ref('RecipeActionRequestBody')}}},
        'responses': dict({'200': ok(ref('RecipeAction'), 'The action was queued (start actions: and ran or timed out)')}, **errs(400, 403, 503))}},
    '/recipes/actions/{action_id}/status': get('Status of an action (same store as /state_machine/actions)', ok(ref('ActionStatus'), 'The action status'), [pid('action_id')]),
    '/recipes/{recipe_id}/jobs': get('Jobs of a recipe', ok(arr('Job'), 'Matching jobs'), [pid('recipe_id')] + PAGE),
    '/recipes/{recipe_id}/results': get('Results of a recipe', ok(arr('VisionResult'), 'Matching results'), [pid('recipe_id')] + PAGE),
    '/jobs': get('Jobs started since the plug-in started', ok(arr('Job'), 'Matching jobs'), PAGE, extra=()),
    '/jobs/{job_id}': get('One job', ok(ref('Job'), 'The job'), [pid('job_id')]),
    '/jobs/{job_id}/results': get('Results of a job', ok(arr('VisionResult'), 'Matching results'), [pid('job_id')] + PAGE),
    '/events': get('Events', ok(arr('Event'), 'Matching events'), PAGE, extra=()),
    '/events/{event_id}': get('One event', ok(ref('Event'), 'The event'), [pid('event_id')]),
    '/results': get('Results received since the plug-in started', ok(arr('VisionResult'), 'Matching results'), PAGE, extra=()),
    '/results/{result_id}': get('One result', ok(ref('VisionResult'), 'The result'), [pid('result_id')]),
    '/errors': get('Errors', ok(arr('VisionError'), 'Matching errors'), PAGE, extra=()),
    '/errors/{error_id}': get('One error', ok(ref('VisionError'), 'The error'), [pid('error_id')]),
}

NULLSTR = {'type': ['string', 'null']}
schemas = {
    'ApiError': {'type': 'object', 'required': ['kind', 'message'], 'properties': {'kind': {'type': 'string', 'enum': ['NotFound', 'BadRequest', 'Generic']}, 'message': {'type': 'string'}}},
    'VisionState': {'type': 'string', 'enum': ['Preoperational', 'Initialized', 'Ready', 'SingleExecution', 'ContinuousExecution', 'Halted', 'Error', 'FrontendAccess']},
    'StateMachineInfo': {'type': 'object', 'required': ['state', 'prepared_recipes', 'running_job'], 'properties': {
        'state': ref('VisionState'), 'prepared_recipes': {'type': 'array', 'items': {'type': 'integer', 'minimum': 0}, 'description': '[0] while the line runs a recipe that is not in the recipe library'},
        'running_job': {'type': ['integer', 'null']}}},
    'SystemActionRequestBody': {'type': 'object', 'required': ['action'], 'properties': {'action': {'type': 'string', 'enum': ['Halt', 'Stop', 'Reset', 'Abort', 'SelectModeAutomatic']}}},
    'SystemAction': {'type': 'object', 'required': ['action_id'], 'properties': {'action_id': {'type': 'integer'}}},
    'RecipeActionRequestBody': {'type': 'object', 'required': ['action', 'recipe_id'], 'properties': {
        'action': {'type': 'string', 'enum': ['PrepareRecipe', 'UnprepareRecipe', 'StartSingleJob', 'StartContinuous']},
        'recipe_id': {'type': 'integer', 'minimum': 0, 'maximum': 2147483647},
        'parameters': {'type': ['array', 'null'], 'maxItems': 0, 'description': 'iteration parameters are not supported yet: omit, null or []'},
        'meas_id': NULLSTR, 'part_id': NULLSTR}},
    'RecipeAction': {'type': 'object', 'required': ['action_id', 'job_id'], 'properties': {'action_id': {'type': 'integer'}, 'job_id': {'type': ['integer', 'null']}}},
    'ActionStatus': {'type': 'object', 'required': ['status', 'errors'], 'properties': {'status': {'type': 'string', 'enum': ['Pending', 'Succeeded', 'Failed']}, 'errors': arr('VisionError')}},
    'VisionError': {'type': 'object', 'required': ['error_id', 'severity', 'component', 'code', 'cause', 'action_id', 'brief', 'message'], 'properties': {
        'error_id': {'type': 'integer'}, 'severity': {'type': 'string', 'enum': ['Warning', 'Error', 'Critical']},
        'component': {'type': 'string', 'enum': ['VisionSystem', 'Communicator']}, 'code': {'type': 'integer', 'description': '0xSCNN: S = 1 critical, 2 error, 4 warning'},
        'cause': {'type': ['string', 'null'], 'enum': ['SelectMode', 'PrepareRecipe', 'UnprepareRecipe', 'StartSingleJob', 'StartContinuous', 'Halt', 'Reset', 'Stop', 'Abort', None]},
        'action_id': {'type': ['integer', 'null']}, 'brief': {'type': 'string'}, 'message': {'type': 'string'}}},
    'Recipe': {'type': 'object', 'required': ['recipe_id', 'description', 'is_prepared', 'acquisition_sequence', 'inputs', 'outputs', 'output_data'], 'properties': {
        'recipe_id': {'type': 'integer', 'minimum': 0}, 'description': {'type': 'string'}, 'is_prepared': {'type': 'boolean'}, 'acquisition_sequence': {'type': 'null'},
        'inputs': {'type': 'array', 'maxItems': 0}, 'outputs': {'type': 'array', 'maxItems': 0}, 'output_data': {'type': 'array', 'maxItems': 0}}},
    'Job': {'type': 'object', 'required': ['job_id', 'recipe_id', 'status', 'job_type', 'parameters', 'meas_id', 'part_id'], 'properties': {
        'job_id': {'type': 'integer'}, 'recipe_id': {'type': 'integer'}, 'status': {'type': 'string', 'enum': ['Executing', 'Finished']},
        'job_type': {'type': 'string', 'enum': ['SingleJob', 'ContinuousJob']}, 'parameters': {'type': 'array', 'maxItems': 0}, 'meas_id': NULLSTR, 'part_id': NULLSTR}},
    'VisionResult': {'type': 'object', 'required': ['result_id', 'recipe_id', 'job_id', 'result_state', 'meas_id', 'part_id', 'processing_times', 'creation_date_rfc3339', 'content', 'data_components'], 'properties': {
        'result_id': {'type': 'integer'}, 'recipe_id': {'type': 'integer', 'description': '0 when the recipe is not in the recipe library'}, 'job_id': {'type': 'integer'},
        'result_state': {'type': 'string', 'enum': ['Completed', 'Processing', 'Aborted', 'Failed']}, 'meas_id': NULLSTR, 'part_id': NULLSTR,
        'processing_times': {'oneOf': [{'type': 'null'}, ref('ProcessingTimes')], 'description': 'null when the result has no frame (timeout)'},
        'creation_date_rfc3339': {'type': 'string'},
        'content': {'type': 'object', 'description': 'name to value; invalid or empty values are omitted; multi-values are arrays',
                    'additionalProperties': {'oneOf': [{'type': 'boolean'}, {'type': 'number'}, {'type': 'string'}, {'type': 'array'}]}},
        'data_components': {'type': 'object', 'maxProperties': 0}}},
    'ProcessingTimes': {'type': 'object', 'required': ['execution_start_date_rfc3339', 'execution_end_date_rfc3339', 'acquisition_duration_ms', 'processing_duration_ms'], 'properties': {
        'execution_start_date_rfc3339': {'type': 'string', 'description': 'when the frame reached Quartz (UTC)'},
        'execution_end_date_rfc3339': {'type': 'string', 'description': 'when the result was produced (UTC)'},
        'acquisition_duration_ms': {'type': 'number', 'minimum': 0, 'description': 'time the frame waited for processing; exposure and transfer are not included'},
        'processing_duration_ms': {'type': 'number', 'minimum': 0, 'description': 'flow run time; summed over stations for a single job'}}},
    'Event': {'type': 'object', 'required': ['event_id', 'data', 'cause'], 'properties': {
        'event_id': {'type': 'integer'},
        'data': {'type': 'object', 'required': ['kind'], 'description': 'StateChanged {from, to, action_cause: null}; RecipePrepared / RecipeUnprepared {recipe_id}; JobStarted / Ready {job_id}; ResultReady {result_id}; Error {error_id}',
                 'properties': {'kind': {'type': 'string', 'enum': ['StateChanged', 'RecipePrepared', 'RecipeUnprepared', 'JobStarted', 'Ready', 'ResultReady', 'Error']}}},
        'cause': {'type': 'object', 'description': 'always {action_id: null, origin: {kind: VisionSystem, origin_id: null}}'}}},
}

spec = {
    'openapi': '3.1.0',
    'info': {'title': 'Quartz REST communication plug-in', 'version': '1.0.0',
             'description': 'Paths, field names, pagination and error bodies follow the MERLIC REST plug-in (v1.2.0). Every response carries x-event-session-id (UUID v4); '
                            'it changes whenever the plug-in instance restarts and all stores are emptied. Differences are listed in docs/通讯插件-REST.md section 7.'},
    'servers': [{'url': '/api/v1'}],
    'paths': paths,
    'components': {
        'parameters': {
            'Limit': {'name': 'limit', 'in': 'query', 'required': True, 'schema': {'type': 'integer', 'minimum': 1, 'maximum': 1000}},
            'After': {'name': 'after', 'in': 'query', 'description': 'only ids greater than this', 'schema': {'type': 'integer', 'minimum': 0}},
            'Before': {'name': 'before', 'in': 'query', 'description': 'only ids less than this', 'schema': {'type': 'integer', 'minimum': 0}},
            'Direction': {'name': 'direction', 'in': 'query', 'description': 'which end limit is taken from and the order of the list (default new_to_old)', 'schema': {'type': 'string', 'enum': ['new_to_old', 'old_to_new']}}},
        'responses': {'ApiError': {'description': 'Error', 'content': {'application/json': {'schema': ref('ApiError')}}}},
        'schemas': schemas},
}

text = json.dumps(spec, ensure_ascii=False, separators=(',', ':'))
assert ')QZ"' not in text
pieces = []
while text:
    cut = 12000
    if len(text.encode('utf-8')) > cut:
        n = cut
        while len(text[:n].encode('utf-8')) > cut:
            n -= 100
        pieces.append(text[:n])
        text = text[n:]
    else:
        pieces.append(text)
        text = ''
body = '\n           '.join('R"QZ(' + p + ')QZ"' for p in pieces)
func = ('// 20261020 ZJH Quartz REST API 的 OpenAPI 3.1（只列实现了的；路径与字段名照 MERLIC 的 v1.2.0）。Q15e 评审 B-I3：原来手写 YAML 不合法（流式映射里的逗号切断 summary、应答缺 description）——\n'
        '// 改成由字典生成的紧凑 JSON（JSON 也是合法 YAML 1.2：/api/v1/openapi.json 与 openapi.yaml 发同一份），用例整份解析做结构断言。\n'
        '// **不要手改**：改 scripts/gen_rest_openapi.py 里的字典再跑一遍（Q15f 起）\n'
        'inline const char* openApiJson() {\n    return ' + body + ';\n}\n')
src = open(P, encoding='utf-8', newline='').read()
start = src.find('// 20261020 ZJH Quartz REST API 的 OpenAPI 3.1')
end = src.find('}   // namespace quartz::restassets')
assert start > 0 and end > start
src = src[:start] + func + '\n' + src[end:]
open(P, 'w', encoding='utf-8', newline='').write(src)
print('pieces', len(pieces), 'bytes', sum(len(p.encode('utf-8')) for p in pieces))
