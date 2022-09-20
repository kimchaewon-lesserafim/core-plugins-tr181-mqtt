/****************************************************************************
**
** Copyright (c) 2020 SoftAtHome
**
** Redistribution and use in source and binary forms, with or
** without modification, are permitted provided that the following
** conditions are met:
**
** 1. Redistributions of source code must retain the above copyright
** notice, this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above
** copyright notice, this list of conditions and the following
** disclaimer in the documentation and/or other materials provided
** with the distribution.
**
** Subject to the terms and conditions of this license, each
** copyright holder and contributor hereby grants to those receiving
** rights under this license a perpetual, worldwide, non-exclusive,
** no-charge, royalty-free, irrevocable (except for failure to
** satisfy the conditions of this license) patent license to make,
** have made, use, offer to sell, sell, import, and otherwise
** transfer this software, where such license applies only to those
** patent claims, already acquired or hereafter acquired, licensable
** by such copyright holder or contributor that are necessarily
** infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright
** holders and non-copyrightable additions of contributors, in
** source or binary form) alone; or
**
** (b) combination of their Contribution(s) with the work of
** authorship to which such Contribution(s) was added by such
** copyright holder or contributor, if, at the time the Contribution
** is added, such addition causes such combination to be necessarily
** infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any
** copyright holder or contributor is granted under this license,
** whether expressly, by implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
** CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
** INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
** MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR
** CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
** SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
** LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
** USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
** AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
** LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
** ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
** POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/

#define _DEFAULT_SOURCE

#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

#include <debug/sahtrace.h>

#include "mqtt.h"
#include "dm_mqtt.h"
#include "mqtt_interface.h"

static void unpack_usp_props(imtp_tlv_t* tlv, amxc_var_t* usp_props) {
    const imtp_tlv_t* tlv_json = NULL;
    char* json_buffer = NULL;

    tlv_json = imtp_message_get_first_tlv(tlv, imtp_tlv_type_json);
    when_null(tlv_json, exit);

    json_buffer = (char*) calloc(1, tlv_json->length + 1);
    when_null(json_buffer, exit);

    memcpy(json_buffer, (uint8_t*) tlv_json->value + tlv_json->offset, tlv_json->length);

    amxc_var_set(jstring_t, usp_props, json_buffer);
    amxc_var_cast(usp_props, AMXC_VAR_ID_ANY);

exit:
    free(json_buffer);
    return;
}

static int unpack_tlv(imtp_tlv_t* tlv, char** topic,
                      const imtp_tlv_t** protobuf, amxc_var_t* usp_props) {
    int retval = 0;
    const imtp_tlv_t* tlv_next = NULL;

    if(tlv->type != imtp_tlv_type_head) {
        SAH_TRACEZ_ERROR(ME, "TLV does not start with correct type: [%d]", tlv->type);
        retval = -1;
        goto exit;
    }

    tlv_next = imtp_message_get_first_tlv(tlv, imtp_tlv_type_topic);
    if(tlv_next != NULL) {
        (*topic) = (char*) calloc(1, tlv_next->length + 1);
        when_null(*topic, exit);
        strncpy((*topic), (char*) tlv_next->value + tlv_next->offset, tlv_next->length);
    } else {
        SAH_TRACEZ_ERROR(ME, "Did not find topic in TLV chain");
        goto exit;
    }

    tlv_next = imtp_message_get_first_tlv(tlv, imtp_tlv_type_protobuf_bytes);
    if(tlv_next != NULL) {
        *protobuf = tlv_next;
    } else {
        SAH_TRACEZ_ERROR(ME, "Did not find protobuf in TLV chain");
        goto exit;
    }

    unpack_usp_props(tlv, usp_props);

    retval = 0;
exit:
    return retval;
}

static void imtp_reset(mqtt_imtp_t* imtp) {
    when_null(imtp, exit);

    free(imtp->buffer);
    imtp->buffer = NULL;
    imtp->read_len = 0;

exit:
    return;
}

/**
   Returns:
    0 in case len bytes could be read,
    1 in case at least 1 byte, but fewer than len bytes could be read
    -1 in case no bytes could be read (broken connection)
 */
static int imtp_read_part(mqtt_imtp_t* imtp, int len) {
    int retval = -1;
    int read_len = 0;

    read_len = amxb_read_raw(imtp->accepted_ctx,
                             imtp->buffer + imtp->read_len,
                             len);
    if(read_len <= 0) {
        SAH_TRACEZ_ERROR(ME, "Error reading %d bytes of IMTP message, read_len = %d",
                         len, read_len);
        imtp_reset(imtp);
        retval = -1;
        goto exit;
    }

    imtp->read_len += read_len;
    if(read_len < len) {
        retval = 1;
        goto exit;
    }

    retval = 0;
exit:
    return retval;
}

/**
   Returns:
    0 in case full IMTP message could be read,
    1 in case partial IMTP message could be read
    -1 in case no bytes could be read (broken connection)
 */
static int mqtt_read_fd(mqtt_imtp_t* imtp) {
    int retval = -1;
    int header_len = 8;
    imtp_tlv_type_t tlv_type = imtp_tlv_type_head;
    uint32_t imtp_len = 0;

    if(imtp->buffer == NULL) {
        imtp->buffer = calloc(1, header_len);
    }

    if(imtp->read_len < header_len) {
        retval = imtp_read_part(imtp, header_len - imtp->read_len);
        when_failed(retval, exit);
    }

    retval = -1;
    memcpy(&tlv_type, imtp->buffer, 4);
    when_true(tlv_type != imtp_tlv_type_head, exit);
    memcpy(&imtp_len, imtp->buffer + 4, 4);
    when_true(imtp_len < 8, exit);

    // Only realloc memory once; not if this was already done previously
    if(imtp->read_len == header_len) {
        uint8_t* ptr = (uint8_t*) realloc(imtp->buffer, imtp_len + header_len);
        if(ptr == NULL) {
            SAH_TRACEZ_ERROR(ME, "Unable to realloc %d bytes", imtp_len + header_len);
            imtp_reset(imtp);
            retval = -1;
            goto exit;
        } else {
            imtp->buffer = ptr;
        }
    }

    retval = imtp_read_part(imtp, imtp_len - imtp->read_len + header_len);

exit:
    return retval;
}

static void mqtt_accepted_read(int fd, void* priv) {
    int retval = -1;
    mqtt_client_t* client = (mqtt_client_t*) priv;
    mqtt_imtp_t* imtp = client->imtp;
    imtp_tlv_t* tlv = NULL;
    const imtp_tlv_t* tlv_protobuf = NULL;
    char* topic = NULL;
    int msg_id = mqtt_next_msg_id();
    amxc_var_t usp_props;
    SAH_TRACEZ_INFO(ME, "Incoming message on fd: [%d]", fd);

    amxc_var_init(&usp_props);

    retval = mqtt_read_fd(imtp);
    when_failed(retval, exit);

    retval = imtp_message_parse(&tlv, imtp->buffer);
    if(retval < 0) {
        SAH_TRACEZ_ERROR(ME, "Unable to parse TLV message");
        goto exit;
    }

    retval = unpack_tlv(tlv, &topic, &tlv_protobuf, &usp_props);
    when_failed(retval, exit);

    if((topic != NULL) && (tlv_protobuf != NULL)) {
        SAH_TRACEZ_INFO(ME, "Publishing message on topic: %s", topic);
        retval = mqtt_publish(client->con, &msg_id, topic, tlv_protobuf->length,
                              (uint8_t*) tlv_protobuf->value + tlv_protobuf->offset,
                              1, false, &usp_props);
        if(retval < 0) {
            SAH_TRACEZ_ERROR(ME, "Failed to publish message");
            // Don't want to break connection if publish failed, so no goto exit
        }
    } else {
        SAH_TRACEZ_WARNING(ME, "Not publishing, missing information: topic = [%s], protobuf = [%p]",
                           topic, (void*) tlv_protobuf);
    }

    retval = 0;
exit:
    if(retval != 1) { // If read finished, reset imtp buffer (freeing memory will be done with imtp_tlv_delete)
        imtp->read_len = 0;
        imtp->buffer = NULL;
    }
    if(retval < 0) {
        SAH_TRACEZ_ERROR(ME, "Error reading data from socket, removing accepted connection");
        amxo_connection_remove(mqtt_get_parser(), fd);
        amxb_free(&imtp->accepted_ctx);
        imtp->accepted_ctx = NULL;
    }
    amxc_var_clean(&usp_props);
    free(topic);
    imtp_tlv_delete(&tlv);
    return;
}

static void client_connection_accept(int fd, void* priv) {
    int retval = -1;
    mqtt_client_t* client = (mqtt_client_t*) priv;
    mqtt_imtp_t* imtp = client->imtp;

    retval = amxb_accept(imtp->listen_ctx, &imtp->accepted_ctx);
    if(retval != 0) {
        SAH_TRACEZ_WARNING(ME, "Failed to accept incoming connection, retval = [%d]", retval);
        goto exit;
    }

    // Stop listening for other connections
    amxo_connection_remove(mqtt_get_parser(), fd);
    amxb_free(&imtp->listen_ctx);
    imtp->listen_ctx = NULL;

    // Add accepted connection to event loop
    amxo_connection_add(mqtt_get_parser(),
                        amxb_get_fd(imtp->accepted_ctx),
                        mqtt_accepted_read,
                        NULL,
                        (amxo_con_type_t) CON_ACCEPTED,
                        client);

    SAH_TRACEZ_INFO(ME, "Accepted incoming connection on listen socket with fd: [%d]",
                    amxb_get_fd(imtp->accepted_ctx));

exit:
    return;
}

void mqtt_reconnect_cb(UNUSED const char* const sig_name,
                       UNUSED const amxc_var_t* const data,
                       void* const priv) {
    amxd_object_t* object = (amxd_object_t*) priv;
    amxd_trans_t trans;

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, object);
    amxd_trans_set_value(bool, &trans, "Enable", true);
    amxd_trans_apply(&trans, mqtt_get_dm());
    amxd_trans_clean(&trans);

    amxp_slot_disconnect_with_priv(NULL, mqtt_reconnect_cb, priv);
}

amxd_status_t _Client_publish(amxd_object_t* object,
                              UNUSED amxd_function_t* func,
                              amxc_var_t* args,
                              UNUSED amxc_var_t* ret) {
    amxd_status_t retval = amxd_status_unknown_error;
    mqtt_client_t* client = NULL;
    const char* topic = NULL;
    const char* payload = NULL;
    int msg_id = mqtt_next_msg_id();

    when_null(object, exit);

    client = (mqtt_client_t*) object->priv;
    when_null(client, exit);

    topic = GET_CHAR(args, "topic");
    payload = GET_CHAR(args, "payload");

    SAH_TRACE_INFO("publishing to [%s]", topic);
    mqtt_publish(client->con,
                 &msg_id,
                 topic,
                 strlen(payload),
                 payload,
                 1,
                 false,
                 NULL);

    retval = amxd_status_ok;
exit:
    return retval;
}

amxd_status_t _Client_CreateListenSocket(amxd_object_t* object,
                                         UNUSED amxd_function_t* func,
                                         amxc_var_t* args,
                                         UNUSED amxc_var_t* ret) {
    amxd_status_t status = amxd_status_unknown_error;
    const char* uri = NULL;
    amxb_bus_ctx_t* ctx = NULL;
    mqtt_client_t* client = NULL;
    mqtt_imtp_t* imtp = NULL;

    when_null(object, exit);

    if(object->priv == NULL) {
        client = calloc(1, sizeof(mqtt_client_t));
        client->imtp = calloc(1, sizeof(mqtt_imtp_t));
        object->priv = client;
    } else {
        client = (mqtt_client_t*) object->priv;
    }
    imtp = client->imtp;

    if(imtp->accepted_ctx != NULL) {
        status = amxd_status_duplicate;
        SAH_TRACEZ_ERROR(ME, "Client already has an accepted connection");
        goto exit;
    }

    status = amxd_status_duplicate;
    when_true(imtp->listen_ctx != NULL, exit);

    uri = GET_CHAR(args, "uri");
    status = amxd_status_unknown_error;
    amxb_listen(&ctx, uri);
    when_null(ctx, exit);

    imtp->listen_ctx = ctx;
    ctx->dm = mqtt_get_dm();

    amxo_connection_add(mqtt_get_parser(),
                        amxb_get_fd(ctx),
                        client_connection_accept,
                        NULL,
                        (amxo_con_type_t) CON_LISTEN,
                        client);

    status = amxd_status_ok;
exit:
    return status;
}

amxd_status_t _Client_ForceReconnect(amxd_object_t* object,
                                     amxd_function_t* func,
                                     UNUSED amxc_var_t* args,
                                     amxc_var_t* ret) {
    amxc_var_t params;
    amxd_trans_t trans;
    amxd_status_t status = amxd_status_unknown_error;
    mqtt_client_t* client = (mqtt_client_t*) object->priv;

    amxc_var_init(&params);
    amxd_trans_init(&trans);

    when_null(client, exit);

    amxd_object_get_params(object, &params, amxd_dm_access_public);
    when_false(strcmp(GET_CHAR(&params, "Status"), "Connected") == 0, exit);

    amxd_trans_select_object(&trans, object);
    amxd_trans_set_value(bool, &trans, "Enable", false);
    status = amxd_trans_apply(&trans, mqtt_get_dm());
    when_failed(status, exit);

    // TODO: provide cancel callback
    amxd_function_defer(func, &client->reconnect_id, ret, NULL, NULL);
    client->reconnect_busy = true;

    amxp_slot_connect(NULL, "mqtt:disconnected", NULL, mqtt_reconnect_cb, object);

    status = amxd_status_deferred;
exit:
    amxc_var_clean(&params);
    amxd_trans_clean(&trans);

    return status;
}
