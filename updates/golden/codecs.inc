/* The codecs of the eighteen payload types of tpp.updates.v1 over nanopb's messages and the adapter: the lines that join the generated service API to nanopb. Include it once in a
   .c file, after the generated updates.service.h; the glue and the host each do. */
#ifndef TPP_UPDATES_SERVICE_CODECS_H_
#define TPP_UPDATES_SERVICE_CODECS_H_

#include "tpp/link/nanopb.h"

/* One DEFINE for each payload type: the encode and decode functions over nanopb, and the check that nanopb's struct holds the generated bound. */
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_InspectUpdateStatusRequest, UPDATES_LINK_INSPECT_UPDATE_STATUS_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_InspectUpdateStatusResponse, UPDATES_LINK_INSPECT_UPDATE_STATUS_RESPONSE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_OfferUpdateRequest, UPDATES_LINK_OFFER_UPDATE_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_OfferUpdateResponse, UPDATES_LINK_OFFER_UPDATE_RESPONSE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_UploadImageRequest, UPDATES_LINK_UPLOAD_IMAGE_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_UploadImageResponse, UPDATES_LINK_UPLOAD_IMAGE_RESPONSE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_ApplyUpdateRequest, UPDATES_LINK_APPLY_UPDATE_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_ApplyUpdateResponse, UPDATES_LINK_APPLY_UPDATE_RESPONSE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_ConfirmUpdateRequest, UPDATES_LINK_CONFIRM_UPDATE_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_ConfirmUpdateResponse, UPDATES_LINK_CONFIRM_UPDATE_RESPONSE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_RevertUpdateRequest, UPDATES_LINK_REVERT_UPDATE_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_RevertUpdateResponse, UPDATES_LINK_REVERT_UPDATE_RESPONSE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_CancelUpdateRequest, UPDATES_LINK_CANCEL_UPDATE_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_CancelUpdateResponse, UPDATES_LINK_CANCEL_UPDATE_RESPONSE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_ReplayUpdateAttemptsRequest, UPDATES_LINK_REPLAY_UPDATE_ATTEMPTS_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_ReplayUpdateAttemptsResponse, UPDATES_LINK_REPLAY_UPDATE_ATTEMPTS_RESPONSE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_PublishUpdateProgressRequest, UPDATES_LINK_PUBLISH_UPDATE_PROGRESS_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_updates_v1_PublishUpdateEventRequest, UPDATES_LINK_PUBLISH_UPDATE_EVENT_REQUEST_MAX_SIZE);

#define TPP_UPDATES_CODEC(NAME, TYPE) TPP_LINK_NANOPB_CODEC(TYPE, UPDATES_LINK_##NAME##_MAX_SIZE)
/** The codecs of the service Updates: the generated struct, filled with the adapter's codecs. */
static const updates_link_codecs g_codecs = {
    .struct_size = sizeof(updates_link_codecs),
    .codec_id = TPP_LINK_CODEC_PROTOBUF,
    .inspect_update_status_request = TPP_UPDATES_CODEC(INSPECT_UPDATE_STATUS_REQUEST, tpp_updates_v1_InspectUpdateStatusRequest),
    .inspect_update_status_response = TPP_UPDATES_CODEC(INSPECT_UPDATE_STATUS_RESPONSE, tpp_updates_v1_InspectUpdateStatusResponse),
    .offer_update_request = TPP_UPDATES_CODEC(OFFER_UPDATE_REQUEST, tpp_updates_v1_OfferUpdateRequest),
    .offer_update_response = TPP_UPDATES_CODEC(OFFER_UPDATE_RESPONSE, tpp_updates_v1_OfferUpdateResponse),
    .upload_image_request = TPP_UPDATES_CODEC(UPLOAD_IMAGE_REQUEST, tpp_updates_v1_UploadImageRequest),
    .upload_image_response = TPP_UPDATES_CODEC(UPLOAD_IMAGE_RESPONSE, tpp_updates_v1_UploadImageResponse),
    .apply_update_request = TPP_UPDATES_CODEC(APPLY_UPDATE_REQUEST, tpp_updates_v1_ApplyUpdateRequest),
    .apply_update_response = TPP_UPDATES_CODEC(APPLY_UPDATE_RESPONSE, tpp_updates_v1_ApplyUpdateResponse),
    .confirm_update_request = TPP_UPDATES_CODEC(CONFIRM_UPDATE_REQUEST, tpp_updates_v1_ConfirmUpdateRequest),
    .confirm_update_response = TPP_UPDATES_CODEC(CONFIRM_UPDATE_RESPONSE, tpp_updates_v1_ConfirmUpdateResponse),
    .revert_update_request = TPP_UPDATES_CODEC(REVERT_UPDATE_REQUEST, tpp_updates_v1_RevertUpdateRequest),
    .revert_update_response = TPP_UPDATES_CODEC(REVERT_UPDATE_RESPONSE, tpp_updates_v1_RevertUpdateResponse),
    .cancel_update_request = TPP_UPDATES_CODEC(CANCEL_UPDATE_REQUEST, tpp_updates_v1_CancelUpdateRequest),
    .cancel_update_response = TPP_UPDATES_CODEC(CANCEL_UPDATE_RESPONSE, tpp_updates_v1_CancelUpdateResponse),
    .replay_update_attempts_request = TPP_UPDATES_CODEC(REPLAY_UPDATE_ATTEMPTS_REQUEST, tpp_updates_v1_ReplayUpdateAttemptsRequest),
    .replay_update_attempts_response = TPP_UPDATES_CODEC(REPLAY_UPDATE_ATTEMPTS_RESPONSE, tpp_updates_v1_ReplayUpdateAttemptsResponse),
    .publish_update_progress_request = TPP_UPDATES_CODEC(PUBLISH_UPDATE_PROGRESS_REQUEST, tpp_updates_v1_PublishUpdateProgressRequest),
    .publish_update_event_request = TPP_UPDATES_CODEC(PUBLISH_UPDATE_EVENT_REQUEST, tpp_updates_v1_PublishUpdateEventRequest),
};
#endif
