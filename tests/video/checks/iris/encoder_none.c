/* SPDX-License-Identifier: GPL-2.0-only */
/* The media test links no encoder: this driver never opens one. */
#include "QcomIrisSession.h"
int qcom_iris_encoder_set_format(struct qcom_iris_session *s, uint32_t w, uint32_t h, uint32_t stride, uint32_t scanline, uint32_t rate)
{ (void)s; (void)w; (void)h; (void)stride; (void)scanline; (void)rate; return -1; }
int qcom_iris_encoder_start_input(struct qcom_iris_session *s) { (void)s; return -1; }
int qcom_iris_encoder_start_output(struct qcom_iris_session *s) { (void)s; return -1; }
int qcom_iris_encoder_drain(struct qcom_iris_session *s) { (void)s; return -1; }
int qcom_iris_encoder_resume(struct qcom_iris_session *s) { (void)s; return -1; }
