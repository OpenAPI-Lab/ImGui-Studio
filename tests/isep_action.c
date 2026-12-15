/* Independent ABI 1.2 action module. */
#include <imguistudio/isep/sdk.h>
#ifndef ACTION_REVISION
#define ACTION_REVISION "1"
#endif
static isep_status ISEP_CALL live(isep_handle g) { return g ? ISEP_OK : ISEP_INVALID; }
static isep_status ISEP_CALL ids(isep_handle r,isep_write write) {
  return write(r,(isep_text){"status",6});
}
static isep_status ISEP_CALL create(isep_handle g,isep_handle i,isep_text id) {
  return g && i && id.length == 6 ? ISEP_OK : ISEP_INVALID;
}
static isep_status ISEP_CALL destroy(isep_handle g,isep_handle i) { return g && i ? ISEP_OK : ISEP_INVALID; }
static isep_status ISEP_CALL invoke(const isep_host *host,const isep_action_call *call) {
  const char message[] = "Action revision " ACTION_REVISION;
  const isep_text text = {message,sizeof(message)-1};
  if (!host || !call || call->size < sizeof(*call) || call->reserved || !call->generation || !call->instance ||
      call->result(call->invocation + 1,text) != ISEP_INVALID ||
      call->result(call->invocation,(isep_text){"\xff",1}) != ISEP_INVALID ||
      call->result(call->invocation,text) != ISEP_OK ||
      call->result(call->invocation,text) != ISEP_INVALID ||
      host->log(call->invocation,(isep_text){"logged separately",17}) != ISEP_OK)
    return ISEP_FAILURE;
  return ISEP_OK;
}
static const isep_action_module module = {
  {{ {sizeof(isep_action_module),1,2,ISEP_ACTION}, ISEP_ACTION,live,ids,create,0,destroy,live },
    0,0,0,0,0,0,0,0,0},invoke
};
ISEP_PUBLIC isep_status ISEP_CALL isep_query_v1(const isep_host *host,const isep_module **result) {
  if (!host || host->header.minor < 2 || !(host->header.capabilities & ISEP_ACTION))
    return ISEP_INCOMPATIBLE;
  *result = &module.prefix.base;
  return ISEP_OK;
}
