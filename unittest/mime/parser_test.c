#include "mime_tests.h"

#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mailimf.h"
#include "mailmime.h"
#include "mmapstring.h"

static jmp_buf test_abort;
static test_failure_callback active_failure_callback;
static void * active_failure_context;
static const char * active_fixture_root;

static void fail_assertion(const char * file, unsigned line,
    const char * expression)
{
  if (active_failure_callback != NULL)
    active_failure_callback(file, line, expression, "assertion failed",
        active_failure_context);
  longjmp(test_abort, 1);
}

#undef assert
#define assert(condition) \
  do { if (!(condition)) fail_assertion(__FILE__, __LINE__, #condition); } while (0)

static MMAPString * read_fixture(const char * path)
{
  char resolved_path[4096];
  FILE * f;
  MMAPString * result;
  int ch;
  int previous = 0;

  assert(snprintf(resolved_path, sizeof(resolved_path), "%s/%s",
      active_fixture_root, path) < (int) sizeof(resolved_path));
  f = fopen(resolved_path, "rb");
  assert(f != NULL);

  result = mmap_string_new("");
  assert(result != NULL);

  while ((ch = fgetc(f)) != EOF) {
    if (ch == '\n' && previous != '\r')
      assert(mmap_string_append_c(result, '\r') != NULL);
    assert(mmap_string_append_c(result, (char) ch) != NULL);
    previous = ch;
  }

  fclose(f);
  return result;
}

static void assert_parse_consumes(int r, size_t indx, const char * input)
{
  assert(r == MAILIMF_NO_ERROR);
  if (indx != strlen(input)) {
    fprintf(stderr, "parse stopped at %lu of %lu for: %s\n",
        (unsigned long) indx, (unsigned long) strlen(input), input);
    assert(indx == strlen(input));
  }
}

static struct mailmime_field * mime_field_at(struct mailmime_fields * fields,
    int index)
{
  clistiter * iter;
  int i;

  iter = clist_begin(fields->fld_list);
  for (i = 0; i < index; i++)
    iter = clist_next(iter);

  assert(iter != NULL);
  return clist_content(iter);
}

static struct mailmime_parameter * parameter_at(
    struct mailmime_content * content, int index)
{
  clistiter * iter;
  int i;

  iter = clist_begin(content->ct_parameters);
  for (i = 0; i < index; i++)
    iter = clist_next(iter);

  assert(iter != NULL);
  return clist_content(iter);
}

static struct mailmime_disposition_parm * disposition_parameter_at(
    struct mailmime_disposition * disposition, int index)
{
  clistiter * iter;
  int i;

  iter = clist_begin(disposition->dsp_parms);
  for (i = 0; i < index; i++)
    iter = clist_next(iter);

  assert(iter != NULL);
  return clist_content(iter);
}

static void check_content_type(const char * input, int top_type,
    int concrete_type, const char * subtype, int parameter_count)
{
  struct mailmime_content * content;
  size_t indx;
  int r;

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(input, strlen(input), &indx, &content);
  assert_parse_consumes(r, indx, input);
  assert(content != NULL);
  assert(content->ct_type->tp_type == top_type);
  if (top_type == MAILMIME_TYPE_DISCRETE_TYPE) {
    assert(content->ct_type->tp_data.tp_discrete_type->dt_type ==
        concrete_type);
  }
  else {
    assert(content->ct_type->tp_data.tp_composite_type->ct_type ==
        concrete_type);
  }
  assert(strcasecmp(content->ct_subtype, subtype) == 0);
  assert(clist_count(content->ct_parameters) == parameter_count);
  mailmime_content_free(content);
}

static void check_content_type_grammar(void)
{
  struct mailmime_content * content;
  struct mailmime_parameter * parameter;
  size_t indx;
  int r;

  check_content_type("text/plain", MAILMIME_TYPE_DISCRETE_TYPE,
      MAILMIME_DISCRETE_TYPE_TEXT, "plain", 0);
  check_content_type("image/jpeg", MAILMIME_TYPE_DISCRETE_TYPE,
      MAILMIME_DISCRETE_TYPE_IMAGE, "jpeg", 0);
  check_content_type("audio/basic", MAILMIME_TYPE_DISCRETE_TYPE,
      MAILMIME_DISCRETE_TYPE_AUDIO, "basic", 0);
  check_content_type("video/mpeg", MAILMIME_TYPE_DISCRETE_TYPE,
      MAILMIME_DISCRETE_TYPE_VIDEO, "mpeg", 0);
  check_content_type("application/postscript", MAILMIME_TYPE_DISCRETE_TYPE,
      MAILMIME_DISCRETE_TYPE_APPLICATION, "postscript", 0);
  check_content_type("x-private/x-body", MAILMIME_TYPE_DISCRETE_TYPE,
      MAILMIME_DISCRETE_TYPE_EXTENSION, "x-body", 0);
  check_content_type("message/rfc822", MAILMIME_TYPE_COMPOSITE_TYPE,
      MAILMIME_COMPOSITE_TYPE_MESSAGE, "rfc822", 0);
  check_content_type("multipart/mixed", MAILMIME_TYPE_COMPOSITE_TYPE,
      MAILMIME_COMPOSITE_TYPE_MULTIPART, "mixed", 0);

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(
      "Multipart/Mixed; boundary=\"abc?=()+_,-./:\"; charset=us-ascii; name=\"a;b.txt\"",
      strlen("Multipart/Mixed; boundary=\"abc?=()+_,-./:\"; charset=us-ascii; name=\"a;b.txt\""),
      &indx, &content);
  assert_parse_consumes(r, indx,
      "Multipart/Mixed; boundary=\"abc?=()+_,-./:\"; charset=us-ascii; name=\"a;b.txt\"");
  assert(content->ct_type->tp_type == MAILMIME_TYPE_COMPOSITE_TYPE);
  assert(content->ct_type->tp_data.tp_composite_type->ct_type ==
      MAILMIME_COMPOSITE_TYPE_MULTIPART);
  assert(strcasecmp(content->ct_subtype, "mixed") == 0);
  assert(clist_count(content->ct_parameters) == 3);

  parameter = parameter_at(content, 0);
  assert(strcasecmp(parameter->pa_name, "boundary") == 0);
  assert(strcmp(parameter->pa_value, "abc?=()+_,-./:") == 0);

  parameter = parameter_at(content, 1);
  assert(strcasecmp(parameter->pa_name, "charset") == 0);
  assert(strcmp(parameter->pa_value, "us-ascii") == 0);

  parameter = parameter_at(content, 2);
  assert(strcasecmp(parameter->pa_name, "name") == 0);
  assert(strcmp(parameter->pa_value, "a;b.txt") == 0);

  mailmime_content_free(content);
}

static void check_encoding_grammar(void)
{
  static const struct {
    const char * input;
    int type;
  } cases[] = {
    { "7bit", MAILMIME_MECHANISM_7BIT },
    { "8bit", MAILMIME_MECHANISM_8BIT },
    { "binary", MAILMIME_MECHANISM_BINARY },
    { "quoted-printable", MAILMIME_MECHANISM_QUOTED_PRINTABLE },
    { "base64", MAILMIME_MECHANISM_BASE64 },
    { "x-custom-token", MAILMIME_MECHANISM_TOKEN }
  };
  size_t i;

  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    struct mailmime_mechanism * mechanism;
    size_t indx;
    int r;

    indx = 0;
    mechanism = NULL;
    r = mailmime_encoding_parse(cases[i].input, strlen(cases[i].input),
        &indx, &mechanism);
    assert_parse_consumes(r, indx, cases[i].input);
    assert(mechanism->enc_type == cases[i].type);
    if (cases[i].type == MAILMIME_MECHANISM_TOKEN)
      assert(strcmp(mechanism->enc_token, "x-custom-token") == 0);
    mailmime_mechanism_free(mechanism);
  }
}

static void check_field_grammar(void)
{
  struct mailimf_fields * imf_fields;
  struct mailmime_fields * mime_fields;
  struct mailmime_field * field;
  MMAPString * input;
  size_t indx;
  int r;

  input = read_fixture("fields/rfc2045-headers.eml");
  indx = 0;
  imf_fields = NULL;
  r = mailimf_fields_parse(input->str, input->len, &indx, &imf_fields);
  assert(r == MAILIMF_NO_ERROR);
  assert(indx == input->len);

  mime_fields = NULL;
  r = mailmime_fields_parse(imf_fields, &mime_fields);
  assert(r == MAILIMF_NO_ERROR);
  assert(clist_count(mime_fields->fld_list) == 5);

  field = mime_field_at(mime_fields, 0);
  assert(field->fld_type == MAILMIME_FIELD_VERSION);
  assert(field->fld_data.fld_version == ((1 << 16) + 0));

  field = mime_field_at(mime_fields, 1);
  assert(field->fld_type == MAILMIME_FIELD_TYPE);
  assert(field->fld_data.fld_content->ct_type->tp_type ==
      MAILMIME_TYPE_COMPOSITE_TYPE);
  assert(mailmime_content_param_get(field->fld_data.fld_content,
        "boundary") != NULL);

  field = mime_field_at(mime_fields, 2);
  assert(field->fld_type == MAILMIME_FIELD_TRANSFER_ENCODING);
  assert(field->fld_data.fld_encoding->enc_type ==
      MAILMIME_MECHANISM_QUOTED_PRINTABLE);

  field = mime_field_at(mime_fields, 3);
  assert(field->fld_type == MAILMIME_FIELD_ID);
  assert(strcmp(field->fld_data.fld_id, "part.1234@example.test") == 0);

  field = mime_field_at(mime_fields, 4);
  assert(field->fld_type == MAILMIME_FIELD_DESCRIPTION);
  assert(strstr(field->fld_data.fld_description, "RFC_2045_description") !=
      NULL);

  mailmime_fields_free(mime_fields);
  mailimf_fields_free(imf_fields);
  mmap_string_free(input);
}

static void check_encoded_structured_field_recovery(void)
{
  static const char expected_filename[] =
      "\xD1\x82\xD0\xB5\xD1\x81\xD1\x82.png";
  struct mailimf_fields * imf_fields;
  struct mailmime_fields * mime_fields;
  struct mailmime_field * field;
  struct mailmime_parameter * parameter;
  struct mailmime_disposition_parm * disposition_parameter;
  const char * input;
  size_t indx;
  int r;

  input =
      "Content-Type: =?koi8-r?Q?image/png=3B_x-unix-mode=3D0644=3B_name=3D=22=D4=C5?=\r\n"
      " =?koi8-r?Q?=D3=D4=2Epng=22?=\r\n"
      "Content-Disposition: =?koi8-r?Q?attachment=3B_filename=3D=22=D4=C5=D3=D4=2Epng=22?=\r\n";
  indx = 0;
  imf_fields = NULL;
  r = mailimf_fields_parse(input, strlen(input), &indx, &imf_fields);
  assert(r == MAILIMF_NO_ERROR);
  assert(indx == strlen(input));

  mime_fields = NULL;
  r = mailmime_fields_parse(imf_fields, &mime_fields);
  assert(r == MAILIMF_NO_ERROR);
  assert(clist_count(mime_fields->fld_list) == 2);

  field = mime_field_at(mime_fields, 0);
  assert(field->fld_type == MAILMIME_FIELD_TYPE);
  assert(field->fld_data.fld_content->ct_type->tp_type ==
      MAILMIME_TYPE_DISCRETE_TYPE);
  assert(field->fld_data.fld_content->ct_type->tp_data.tp_discrete_type->dt_type ==
      MAILMIME_DISCRETE_TYPE_IMAGE);
  assert(strcasecmp(field->fld_data.fld_content->ct_subtype, "png") == 0);
  assert(clist_count(field->fld_data.fld_content->ct_parameters) == 2);

  parameter = parameter_at(field->fld_data.fld_content, 0);
  assert(strcasecmp(parameter->pa_name, "x-unix-mode") == 0);
  assert(strcmp(parameter->pa_value, "0644") == 0);

  parameter = parameter_at(field->fld_data.fld_content, 1);
  assert(strcasecmp(parameter->pa_name, "name") == 0);
  assert(strcmp(parameter->pa_value, expected_filename) == 0);

  field = mime_field_at(mime_fields, 1);
  assert(field->fld_type == MAILMIME_FIELD_DISPOSITION);
  assert(field->fld_data.fld_disposition->dsp_type->dsp_type ==
      MAILMIME_DISPOSITION_TYPE_ATTACHMENT);
  assert(clist_count(field->fld_data.fld_disposition->dsp_parms) == 1);

  disposition_parameter =
      clist_content(clist_begin(field->fld_data.fld_disposition->dsp_parms));
  assert(disposition_parameter->pa_type == MAILMIME_DISPOSITION_PARM_FILENAME);
  assert(strcmp(disposition_parameter->pa_data.pa_filename,
        expected_filename) == 0);

  mailmime_fields_free(mime_fields);
  mailimf_fields_free(imf_fields);
}

static void check_rfc2231_content_type_parameters(void)
{
  struct mailmime_content * content;
  struct mailmime_parameter * parameter;
  size_t indx;
  int r;

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(
      "application/pdf; name*=utf-8''%E2%82%AC%20rates.pdf",
      strlen("application/pdf; name*=utf-8''%E2%82%AC%20rates.pdf"),
      &indx, &content);
  assert_parse_consumes(r, indx,
      "application/pdf; name*=utf-8''%E2%82%AC%20rates.pdf");
  assert(clist_count(content->ct_parameters) == 1);
  parameter = parameter_at(content, 0);
  assert(strcasecmp(parameter->pa_name, "name") == 0);
  assert(strcmp(parameter->pa_value,
        "\xE2\x82\xAC rates.pdf") == 0);
  assert(strcmp(mailmime_content_param_get(content, "name"),
        "\xE2\x82\xAC rates.pdf") == 0);
  mailmime_content_free(content);

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(
      "application/pdf; name*0*=utf-8''quarterly%20; name*1=report; name*2*=.pdf",
      strlen("application/pdf; name*0*=utf-8''quarterly%20; name*1=report; name*2*=.pdf"),
      &indx, &content);
  assert_parse_consumes(r, indx,
      "application/pdf; name*0*=utf-8''quarterly%20; name*1=report; name*2*=.pdf");
  assert(clist_count(content->ct_parameters) == 1);
  assert(strcmp(mailmime_content_param_get(content, "name"),
        "quarterly report.pdf") == 0);
  mailmime_content_free(content);

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(
      "application/pdf; name=\"fallback.pdf\"; name*=utf-8''real.pdf",
      strlen("application/pdf; name=\"fallback.pdf\"; name*=utf-8''real.pdf"),
      &indx, &content);
  assert_parse_consumes(r, indx,
      "application/pdf; name=\"fallback.pdf\"; name*=utf-8''real.pdf");
  assert(clist_count(content->ct_parameters) == 1);
  assert(strcmp(mailmime_content_param_get(content, "name"),
        "real.pdf") == 0);
  mailmime_content_free(content);

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(
      "application/pdf; name*=utf-8''bad%",
      strlen("application/pdf; name*=utf-8''bad%"),
      &indx, &content);
  assert_parse_consumes(r, indx,
      "application/pdf; name*=utf-8''bad%");
  assert(strcmp(mailmime_content_param_get(content, "name"), "bad%") == 0);
  mailmime_content_free(content);

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(
      "application/pdf; name*=utf-8''bad%A",
      strlen("application/pdf; name*=utf-8''bad%A"),
      &indx, &content);
  assert_parse_consumes(r, indx,
      "application/pdf; name*=utf-8''bad%A");
  assert(strcmp(mailmime_content_param_get(content, "name"), "bad%A") == 0);
  mailmime_content_free(content);

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(
      "application/pdf; name=\"fallback.pdf\"; name*1*=ignored.pdf",
      strlen("application/pdf; name=\"fallback.pdf\"; name*1*=ignored.pdf"),
      &indx, &content);
  assert_parse_consumes(r, indx,
      "application/pdf; name=\"fallback.pdf\"; name*1*=ignored.pdf");
  assert(clist_count(content->ct_parameters) == 2);
  assert(strcmp(mailmime_content_param_get(content, "name"),
        "fallback.pdf") == 0);
  mailmime_content_free(content);
}

static void check_rfc2231_content_disposition_filename(void)
{
  struct mailmime_disposition * disposition;
  struct mailmime_disposition_parm * parameter;
  size_t indx;
  int r;

  indx = 0;
  disposition = NULL;
  r = mailmime_disposition_parse(
      "attachment; filename*=utf-8''%E2%82%AC%20rates.pdf",
      strlen("attachment; filename*=utf-8''%E2%82%AC%20rates.pdf"),
      &indx, &disposition);
  assert_parse_consumes(r, indx,
      "attachment; filename*=utf-8''%E2%82%AC%20rates.pdf");
  assert(clist_count(disposition->dsp_parms) == 1);
  parameter = disposition_parameter_at(disposition, 0);
  assert(parameter->pa_type == MAILMIME_DISPOSITION_PARM_FILENAME);
  assert(strcmp(parameter->pa_data.pa_filename,
        "\xE2\x82\xAC rates.pdf") == 0);
  mailmime_disposition_free(disposition);

  indx = 0;
  disposition = NULL;
  r = mailmime_disposition_parse(
      "attachment; filename=\"fallback.pdf\"; filename*0*=utf-8''real%20; filename*1*=name.pdf",
      strlen("attachment; filename=\"fallback.pdf\"; filename*0*=utf-8''real%20; filename*1*=name.pdf"),
      &indx, &disposition);
  assert_parse_consumes(r, indx,
      "attachment; filename=\"fallback.pdf\"; filename*0*=utf-8''real%20; filename*1*=name.pdf");
  assert(clist_count(disposition->dsp_parms) == 1);
  parameter = disposition_parameter_at(disposition, 0);
  assert(parameter->pa_type == MAILMIME_DISPOSITION_PARM_FILENAME);
  assert(strcmp(parameter->pa_data.pa_filename, "real name.pdf") == 0);
  mailmime_disposition_free(disposition);
}

static void check_rfc2231_group_order(void)
{
  static const struct {
    const char * name;
    const char * value;
  } expected[] = {
    { "charset", "utf-8" },
    { "bad*x", "keep" },
    { "lost*1", "keep" },
    { "plain", "keep" },
    { "Name", "first second" },
    { "other", "AB" },
    { "gap", "prefix" },
    { "single", "first" },
    { "fallback", "extended" },
    { "split", "\xE2\x82\xAC" },
  };
  const char * input = "application/pdf; charset=utf-8; Name*1=second; "
      "other*1=B; name=old; bad*x=keep; lost*1=keep; "
      "name*0*=utf-8''first%20; NAME*0=duplicate; name*=ignored; "
      "other*0=A; gap*0=prefix; gap*2=ignored; plain=keep; "
      "single*=first; single*=duplicate; fallback*2=ignored; "
      "fallback*=extended; split*0*=utf-8''%E2; split*1*=%82%AC";
  struct mailmime_content * content;
  clistiter * cur;
  size_t indx;
  size_t i;
  int r;

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(input, strlen(input), &indx, &content);
  assert_parse_consumes(r, indx, input);
  assert(clist_count(content->ct_parameters) ==
      sizeof(expected) / sizeof(expected[0]));
  i = 0;
  for(cur = clist_begin(content->ct_parameters) ; cur != NULL ; cur = clist_next(cur)) {
    struct mailmime_parameter * param = clist_content(cur);
    assert(strcmp(param->pa_name, expected[i].name) == 0);
    assert(strcmp(param->pa_value, expected[i].value) == 0);
    i ++;
  }
  mailmime_content_free(content);
}

static void check_rfc2231_adjacent_groups(void)
{
  const char * input = "text/plain; a*=one; B*=two; c*=three";
  struct mailmime_content * content;
  size_t indx;
  int r;

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(input, strlen(input), &indx, &content);
  assert_parse_consumes(r, indx, input);
  assert(clist_count(content->ct_parameters) == 3);
  assert(strcmp(parameter_at(content, 0)->pa_name, "a") == 0);
  assert(strcmp(parameter_at(content, 0)->pa_value, "one") == 0);
  assert(strcmp(parameter_at(content, 1)->pa_name, "B") == 0);
  assert(strcmp(parameter_at(content, 1)->pa_value, "two") == 0);
  assert(strcmp(parameter_at(content, 2)->pa_name, "c") == 0);
  assert(strcmp(parameter_at(content, 2)->pa_value, "three") == 0);
  mailmime_content_free(content);
}

static void check_rfc2231_large_groups(void)
{
  MMAPString * input;
  struct mailmime_content * content;
  clistiter * cur;
  size_t indx;
  int i;
  int r;
  char fragment[80];

  input = mmap_string_new("text/plain");
  assert(input != NULL);
  for(i = 0 ; i < 20000 ; i ++) {
    snprintf(fragment, sizeof(fragment), "; a%d*0*=utf-8''v%d", i, i);
    assert(mmap_string_append(input, fragment) != NULL);
  }
  indx = 0;
  content = NULL;
  r = mailmime_content_parse(input->str, input->len, &indx, &content);
  assert(r == MAILIMF_NO_ERROR);
  assert(indx == input->len);
  assert(clist_count(content->ct_parameters) == 20000);
  i = 0;
  for(cur = clist_begin(content->ct_parameters) ; cur != NULL ; cur = clist_next(cur)) {
    struct mailmime_parameter * param = clist_content(cur);
    snprintf(fragment, sizeof(fragment), "a%d", i);
    assert(strcmp(param->pa_name, fragment) == 0);
    snprintf(fragment, sizeof(fragment), "v%d", i);
    assert(strcmp(param->pa_value, fragment) == 0);
    i ++;
  }
  mailmime_content_free(content);
  mmap_string_free(input);
}

static void check_rfc2231_many_sections(void)
{
  MMAPString * input;
  struct mailmime_content * content;
  struct mailmime_parameter * param;
  size_t indx;
  int i;
  int r;
  char fragment[64];

  input = mmap_string_new("text/plain");
  assert(input != NULL);
  for(i = 4999 ; i >= 0 ; i --) {
    snprintf(fragment, sizeof(fragment), "; name*%d=%c", i, 'a' + i % 26);
    assert(mmap_string_append(input, fragment) != NULL);
  }
  indx = 0;
  content = NULL;
  r = mailmime_content_parse(input->str, input->len, &indx, &content);
  assert(r == MAILIMF_NO_ERROR);
  assert(indx == input->len);
  assert(clist_count(content->ct_parameters) == 1);
  param = parameter_at(content, 0);
  assert(strcmp(param->pa_name, "name") == 0);
  assert(strlen(param->pa_value) == 5000);
  for(i = 0 ; i < 5000 ; i ++)
    assert(param->pa_value[i] == 'a' + i % 26);
  mailmime_content_free(content);
  mmap_string_free(input);
}

static void check_rfc2231_section_overflow(void)
{
  const char * input = "text/plain; name*999999999999999999999999=raw; name*=good";
  struct mailmime_content * content;
  size_t indx;
  int r;

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(input, strlen(input), &indx, &content);
  assert_parse_consumes(r, indx, input);
  assert(clist_count(content->ct_parameters) == 2);
  assert(strcmp(parameter_at(content, 0)->pa_name,
        "name*999999999999999999999999") == 0);
  assert(strcmp(parameter_at(content, 1)->pa_name, "name") == 0);
  assert(strcmp(parameter_at(content, 1)->pa_value, "good") == 0);
  mailmime_content_free(content);
}

static void check_rfc2231_disposition_group_order(void)
{
  const char * input = "attachment; filename=old; filename*1=report.pdf; "
      "other*=value; FILENAME*0*=utf-8''new%20; filename*0=duplicate; filename*=ignored";
  struct mailmime_disposition * disposition;
  struct mailmime_disposition_parm * parameter;
  size_t indx;
  int r;

  indx = 0;
  disposition = NULL;
  r = mailmime_disposition_parse(input, strlen(input), &indx, &disposition);
  assert_parse_consumes(r, indx, input);
  assert(clist_count(disposition->dsp_parms) == 2);
  parameter = disposition_parameter_at(disposition, 0);
  assert(parameter->pa_type == MAILMIME_DISPOSITION_PARM_PARAMETER);
  assert(strcmp(parameter->pa_data.pa_parameter->pa_name, "other*") == 0);
  parameter = disposition_parameter_at(disposition, 1);
  assert(parameter->pa_type == MAILMIME_DISPOSITION_PARM_FILENAME);
  assert(strcmp(parameter->pa_data.pa_filename, "new report.pdf") == 0);
  mailmime_disposition_free(disposition);
}

static void check_transfer_decoders(void)
{
  const char * base64_input = "SGVsbG8sIGJhc2U2NCE=\r\n";
  const char * qp_input = "Hello=2C=20quoted=2Dprintable=21\r\nsoft=\r\n break";
  char * decoded;
  size_t decoded_len;
  size_t indx;
  int r;

  indx = 0;
  decoded = NULL;
  decoded_len = 0;
  r = mailmime_base64_body_parse(base64_input, strlen(base64_input), &indx,
      &decoded, &decoded_len);
  assert(r == MAILIMF_NO_ERROR);
  assert(indx == strlen(base64_input));
  assert(decoded_len == strlen("Hello, base64!"));
  assert(memcmp(decoded, "Hello, base64!", decoded_len) == 0);
  mailmime_decoded_part_free(decoded);

  indx = 0;
  decoded = NULL;
  decoded_len = 0;
  r = mailmime_quoted_printable_body_parse(qp_input, strlen(qp_input), &indx,
      &decoded, &decoded_len, 0);
  assert(r == MAILIMF_NO_ERROR);
  assert(indx == strlen(qp_input));
  assert(decoded_len == strlen("Hello, quoted-printable!\r\nsoft break"));
  assert(memcmp(decoded, "Hello, quoted-printable!\r\nsoft break",
        decoded_len) == 0);
  mailmime_decoded_part_free(decoded);
}

static void check_rfc2047_encoded_words(void)
{
  struct mailmime_encoded_word * word;
  char * phrase;
  size_t indx;
  int has_fwd;
  int missing_closing_quote;
  int r;

  indx = 0;
  word = NULL;
  r = mailmime_encoded_word_parse("=?US-ASCII?Q?Keith_Moore?=",
      strlen("=?US-ASCII?Q?Keith_Moore?="), &indx, &word, &has_fwd,
      &missing_closing_quote);
  assert_parse_consumes(r, indx, "=?US-ASCII?Q?Keith_Moore?=");
  assert(strcmp(word->wd_charset, "US-ASCII") == 0);
  assert(strcmp(word->wd_text, "Keith Moore") == 0);
  assert(has_fwd == 0);
  assert(missing_closing_quote == 0);
  mailmime_encoded_word_free(word);

  indx = 0;
  word = NULL;
  r = mailmime_encoded_word_parse(" =?US-ASCII?B?SGVsbG8=?=",
      strlen(" =?US-ASCII?B?SGVsbG8=?="), &indx, &word, &has_fwd,
      &missing_closing_quote);
  assert_parse_consumes(r, indx, " =?US-ASCII?B?SGVsbG8=?=");
  assert(strcmp(word->wd_text, "Hello") == 0);
  assert(has_fwd == 1);
  mailmime_encoded_word_free(word);

  indx = 0;
  phrase = NULL;
  r = mailmime_encoded_phrase_parse("us-ascii",
      "=?ISO-8859-1?Q?Andr=E9?= Pirard",
      strlen("=?ISO-8859-1?Q?Andr=E9?= Pirard"), &indx, "utf-8", &phrase);
  assert_parse_consumes(r, indx, "=?ISO-8859-1?Q?Andr=E9?= Pirard");
  assert(strstr(phrase, "Pirard") != NULL);
  free(phrase);

  indx = 0;
  phrase = NULL;
  r = mailmime_encoded_phrase_parse("us-ascii",
      "=?ISO-8859-1?B?SWYgeW91IGNhbiByZWFkIHRoaXMgeW8=?=\r\n"
      " =?ISO-8859-2?B?dSB1bmRlcnN0YW5kIHRoZSBleGFtcGxlLg==?=",
      strlen("=?ISO-8859-1?B?SWYgeW91IGNhbiByZWFkIHRoaXMgeW8=?=\r\n"
        " =?ISO-8859-2?B?dSB1bmRlcnN0YW5kIHRoZSBleGFtcGxlLg==?="),
      &indx, "utf-8", &phrase);
  assert(r == MAILIMF_NO_ERROR);
  assert(strstr(phrase, "understand the example.") != NULL);
  free(phrase);
}

static void check_message_file(const char * path, int expected_subparts)
{
  struct mailmime * mime;
  struct mailmime * message_mime;
  MMAPString * input;
  size_t indx;
  int r;

  printf("testing %s\n", path);

  input = read_fixture(path);
  indx = 0;
  mime = NULL;
  r = mailmime_parse(input->str, input->len, &indx, &mime);
  assert(r == MAILIMF_NO_ERROR);
  assert(indx == input->len);
  assert(mime != NULL);
  assert(mime->mm_type == MAILMIME_MESSAGE);
  assert(mime->mm_data.mm_message.mm_fields != NULL);

  message_mime = mime->mm_data.mm_message.mm_msg_mime;
  assert(message_mime != NULL);
  assert(message_mime->mm_type == MAILMIME_MULTIPLE);
  assert(clist_count(message_mime->mm_data.mm_multipart.mm_mp_list) ==
      expected_subparts);

  mailmime_free(mime);
  mmap_string_free(input);
}

static void check_full_rfc822_multipart(void)
{
  struct mailmime * mime;
  struct mailmime * message_mime;
  struct mailmime * part;
  MMAPString * input;
  char * decoded;
  size_t decoded_len;
  size_t indx;
  int r;

  input = read_fixture("messages/rfc822-multipart.eml");
  indx = 0;
  mime = NULL;
  r = mailmime_parse(input->str, input->len, &indx, &mime);
  assert(r == MAILIMF_NO_ERROR);

  message_mime = mime->mm_data.mm_message.mm_msg_mime;
  assert(message_mime->mm_data.mm_multipart.mm_preamble != NULL);

  part = clist_nth_data(message_mime->mm_data.mm_multipart.mm_mp_list, 0);
  assert(part != NULL);
  assert(part->mm_type == MAILMIME_SINGLE);
  assert(part->mm_content_type->ct_type->tp_data.tp_discrete_type->dt_type ==
      MAILMIME_DISCRETE_TYPE_TEXT);
  indx = 0;
  decoded = NULL;
  decoded_len = 0;
  r = mailmime_part_parse(part->mm_body->dt_data.dt_text.dt_data,
      part->mm_body->dt_data.dt_text.dt_length, &indx,
      part->mm_body->dt_encoding, &decoded, &decoded_len);
  assert(r == MAILIMF_NO_ERROR);
  assert(strstr(decoded, "Hello, world!") != NULL);
  assert(strstr(decoded, "soft break") != NULL);
  mailmime_decoded_part_free(decoded);

  part = clist_nth_data(message_mime->mm_data.mm_multipart.mm_mp_list, 1);
  assert(part != NULL);
  assert(part->mm_type == MAILMIME_MESSAGE);
  assert(part->mm_data.mm_message.mm_fields != NULL);
  assert(part->mm_data.mm_message.mm_msg_mime != NULL);
  assert(part->mm_data.mm_message.mm_msg_mime->mm_type == MAILMIME_SINGLE);

  part = clist_nth_data(message_mime->mm_data.mm_multipart.mm_mp_list, 2);
  assert(part != NULL);
  assert(part->mm_type == MAILMIME_SINGLE);
  assert(part->mm_body->dt_encoding == MAILMIME_MECHANISM_BASE64);
  indx = 0;
  decoded = NULL;
  decoded_len = 0;
  r = mailmime_part_parse(part->mm_body->dt_data.dt_text.dt_data,
      part->mm_body->dt_data.dt_text.dt_length, &indx,
      part->mm_body->dt_encoding, &decoded, &decoded_len);
  assert(r == MAILIMF_NO_ERROR);
  assert(decoded_len == strlen("Hello, base64!"));
  assert(memcmp(decoded, "Hello, base64!", decoded_len) == 0);
  mailmime_decoded_part_free(decoded);

  mailmime_free(mime);
  mmap_string_free(input);
}

static void check_truncated_quoted_printable_escape(void)
{
  const char * input = "=4";
  char * decoded;
  size_t decoded_len;
  size_t indx;
  int r;

  indx = 0;
  decoded = NULL;
  decoded_len = 0;
  r = mailmime_part_parse(input, strlen(input), &indx,
      MAILMIME_MECHANISM_QUOTED_PRINTABLE, &decoded, &decoded_len);
  assert(r == MAILIMF_NO_ERROR);
  assert(decoded != NULL);
  assert(decoded_len == strlen(input));
  assert(memcmp(decoded, input, decoded_len) == 0);
  mailmime_decoded_part_free(decoded);
}

static void check_rfc822_multipart_file(void)
{
  check_message_file("messages/rfc822-multipart.eml", 3);
}

static void check_rfc822_alternative_file(void)
{
  check_message_file("messages/rfc822-alternative.eml", 2);
}

static void check_boundary_quoted_pair_quote(void)
{
  const char * input = "multipart/mixed; boundary=\"\\\"\"";
  struct mailmime_content * content;
  char * boundary;
  size_t indx;
  int r;

  indx = 0;
  content = NULL;
  r = mailmime_content_parse(input, strlen(input), &indx, &content);
  assert_parse_consumes(r, indx, input);

  boundary = mailmime_content_param_get(content, "boundary");
  assert(boundary != NULL);
  assert(strcmp(boundary, "\"") == 0);

  boundary = mailmime_extract_boundary(content);
  assert(boundary != NULL);
  assert(strcmp(boundary, "\"") == 0);
  free(boundary);

  mailmime_content_free(content);
}

static MMAPString * build_nested_message(unsigned int message_depth)
{
  MMAPString * input;
  unsigned int i;

  input = mmap_string_new("");
  assert(input != NULL);

  for (i = 0; i < message_depth; i++) {
    assert(mmap_string_append(input,
        "Content-Type: message/rfc822\r\n\r\n") != NULL);
  }

  assert(mmap_string_append(input,
      "Content-Type: text/plain\r\n\r\nbody") != NULL);

  return input;
}

static void check_mime_parse_depth_limit(void)
{
  struct mailmime * mime;
  MMAPString * input;
  size_t indx;
  int r;

  input = build_nested_message(19);
  indx = 0;
  mime = NULL;
  r = mailmime_parse(input->str, input->len, &indx, &mime);
  assert(r == MAILIMF_NO_ERROR);
  assert(mime != NULL);
  mailmime_free(mime);
  mmap_string_free(input);

  input = build_nested_message(20);
  indx = 0;
  mime = NULL;
  r = mailmime_parse(input->str, input->len, &indx, &mime);
  assert(r == MAILIMF_ERROR_PARSE_DEPTH);
  assert(mime == NULL);
  mmap_string_free(input);
}

struct mime_parser_case {
  const char * name;
  void (* run)(void);
};

static const struct mime_parser_case parser_cases[] = {
  { "content type grammar", check_content_type_grammar },
  { "encoding grammar", check_encoding_grammar },
  { "field grammar", check_field_grammar },
  { "encoded structured field recovery", check_encoded_structured_field_recovery },
  { "RFC 2231 content type parameters", check_rfc2231_content_type_parameters },
  { "RFC 2231 disposition filename", check_rfc2231_content_disposition_filename },
  { "RFC 2231 group order", check_rfc2231_group_order },
  { "RFC 2231 adjacent groups", check_rfc2231_adjacent_groups },
  { "RFC 2231 large groups", check_rfc2231_large_groups },
  { "RFC 2231 many sections", check_rfc2231_many_sections },
  { "RFC 2231 section overflow", check_rfc2231_section_overflow },
  { "RFC 2231 disposition group order", check_rfc2231_disposition_group_order },
  { "transfer decoders", check_transfer_decoders },
  { "RFC 2047 encoded words", check_rfc2047_encoded_words },
  { "RFC 822 multipart file", check_rfc822_multipart_file },
  { "RFC 822 alternative file", check_rfc822_alternative_file },
  { "full RFC 822 multipart", check_full_rfc822_multipart },
  { "truncated quoted-printable escape", check_truncated_quoted_printable_escape },
  { "quoted-pair boundary quote", check_boundary_quoted_pair_quote },
  { "MIME parse depth limit", check_mime_parse_depth_limit },
};

size_t mime_parser_test_count(void)
{
  return sizeof(parser_cases) / sizeof(parser_cases[0]);
}

const char * mime_parser_test_name(size_t index)
{
  if (index >= mime_parser_test_count())
    return NULL;
  return parser_cases[index].name;
}

int mime_parser_test_run_case(size_t index, const char * fixture_root,
    test_failure_callback failure_callback, void * context)
{
  if (index >= mime_parser_test_count()) {
    if (failure_callback != NULL)
      failure_callback(__FILE__, __LINE__, "index < mime_parser_test_count()",
          "test case index is out of range", context);
    return -1;
  }

  active_failure_callback = failure_callback;
  active_failure_context = context;
  active_fixture_root = fixture_root;
  if (setjmp(test_abort) != 0)
    return -1;

  parser_cases[index].run();
  return 0;
}

int mime_parser_test_run(void)
{
  size_t index;

  for (index = 0; index < mime_parser_test_count(); index++) {
    if (mime_parser_test_run_case(index, "data", NULL, NULL) != 0)
      abort();
  }

  puts("parser_test: ok");
  return 0;
}
