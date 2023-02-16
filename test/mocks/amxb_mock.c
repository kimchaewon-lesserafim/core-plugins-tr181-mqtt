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

#include <stdlib.h>
#include <stdio.h>
#include <setjmp.h>
#include <stdarg.h>
#include <cmocka.h>
#include <string.h>

#include <yajl/yajl_gen.h>

#include <amxc/amxc.h>
#include <amxj/amxj_variant.h>

#include <imtp/imtp_message.h>

#include "mock.h"
#include "amxb_mock.h"

static void test_add_tlv_mqtt_props(imtp_tlv_t* tlv_head) {
    imtp_tlv_t* tlv_mqtt_props = NULL;
    amxc_var_t usp_props;
    amxc_var_t* user_props = NULL;
    const char* json_str;

    amxc_var_init(&usp_props);
    amxc_var_set_type(&usp_props, AMXC_VAR_ID_HTABLE);
    user_props = amxc_var_add_key(amxc_htable_t, &usp_props, "user-props", NULL);

    amxc_var_add_key(cstring_t, &usp_props, "response-topic", "reply-to-me");
    amxc_var_add_key(cstring_t, &usp_props, "content-type", "application/vnd.bbf.usp.msg");
    amxc_var_add_key(cstring_t, user_props, "usp-err-id", "to-id/msg-id");

    amxc_var_cast(&usp_props, AMXC_VAR_ID_JSON);
    json_str = amxc_var_constcast(jstring_t, &usp_props);

    imtp_tlv_new(&tlv_mqtt_props, imtp_tlv_type_mqtt_props, strlen(json_str),
                 (char*) json_str, 0, IMTP_TLV_COPY);
    imtp_tlv_add(tlv_head, tlv_mqtt_props);

    amxc_var_clean(&usp_props);
}

int __wrap_amxb_listen(UNUSED amxb_bus_ctx_t** ctx,
                       UNUSED const char* uri) {
    int rv = mock_type(int);
    if(rv == 0) {
        *ctx = calloc(1, sizeof(amxb_bus_ctx_t));
    }
    return rv;
}

int __wrap_amxb_accept(UNUSED amxb_bus_ctx_t* listen_ctx,
                       UNUSED amxb_bus_ctx_t** accepted_ctx) {
    *accepted_ctx = calloc(1, sizeof(amxb_bus_ctx_t));
    return 0;
}

int __wrap_amxb_get_fd(UNUSED amxb_bus_ctx_t* ctx) {
    return mock_type(int);
}

void __wrap_amxb_free(UNUSED amxb_bus_ctx_t** ctx) {
    free(*ctx);
    *ctx = NULL;
}

int __wrap_amxb_read_raw(UNUSED const amxb_bus_ctx_t* const ctx,
                         UNUSED void* buf,
                         UNUSED size_t count) {
    imtp_tlv_t* tlv_head = NULL;
    imtp_tlv_t* tlv_pbuf = NULL;
    imtp_tlv_t* tlv_topic = NULL;
    char bytes[4] = {1, 2, 3, 4};
    char topic[] = "test/topic";
    void* bmsg = NULL;
    int offset = 0;
    int bytes_to_copy = 0;

    int rv = mock_type(int);
    switch(rv) {
    case 0:
        goto exit;
        break;
    case 1: // Expected TLV
        imtp_tlv_new(&tlv_head, imtp_tlv_type_head, 0, NULL, 0, IMTP_TLV_TAKE);
        imtp_tlv_new(&tlv_topic, imtp_tlv_type_topic, strlen(topic), topic, 0, IMTP_TLV_COPY);
        imtp_tlv_add(tlv_head, tlv_topic);
        imtp_tlv_new(&tlv_pbuf, imtp_tlv_type_protobuf_bytes, 4, bytes, 0, IMTP_TLV_COPY);
        imtp_tlv_add(tlv_head, tlv_pbuf);
        test_add_tlv_mqtt_props(tlv_head);
        break;
    case 2: // TLV without head
        memcpy(buf, bytes, 4);
        goto exit;
        break;
    case 3: // TLV without topic
        imtp_tlv_new(&tlv_head, imtp_tlv_type_head, 0, NULL, 0, IMTP_TLV_TAKE);
        break;
    case 4: // TLV without protobuf
        imtp_tlv_new(&tlv_head, imtp_tlv_type_head, 0, NULL, 0, IMTP_TLV_TAKE);
        imtp_tlv_new(&tlv_topic, imtp_tlv_type_topic, strlen(topic), topic, 0, IMTP_TLV_COPY);
        imtp_tlv_add(tlv_head, tlv_topic);
        break;
    default:
        break;
    }

    imtp_message_to_bytes(tlv_head, &bmsg);

    // Copy part of TLV message to output buffer
    rv = mock_type(int);
    switch(rv) {
    case 0:
        memcpy(buf, bmsg, 8);
        break;
    case 1:
        memcpy(buf, bmsg + 8, tlv_head->length);
        break;
    case 2:
        bytes_to_copy = mock_type(int);
        offset = mock_type(int);
        memcpy(buf, bmsg + 8 + offset, bytes_to_copy);
    default:
        break;
    }

exit:
    free(bmsg);
    imtp_tlv_delete(&tlv_head);
    return mock_type(int);
}