/*
 * libEtPan! -- a mail stuff library
 */

#ifdef HAVE_CONFIG_H
#	include <config.h>
#endif

#include "mailmime_rfc2231.h"

#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "charconv.h"
#include "mailmime_types.h"
#include "mmapstring.h"

struct rfc2231_name {
  char * base;
  int section;
  int has_section;
  int encoded;
  int valid;
};

static void rfc2231_free_parameter(void * value, void * data)
{
  (void) data;
  mailmime_parameter_free(value);
}

static char * rfc2231_strndup(const char * str, size_t len)
{
  char * result;

  result = malloc(len + 1);
  if (result == NULL)
    return NULL;

  memcpy(result, str, len);
  result[len] = '\0';

  return result;
}

static int rfc2231_hex_value(char ch)
{
  if ((ch >= '0') && (ch <= '9'))
    return ch - '0';
  if ((ch >= 'A') && (ch <= 'F'))
    return ch - 'A' + 10;
  if ((ch >= 'a') && (ch <= 'f'))
    return ch - 'a' + 10;

  return -1;
}

static int rfc2231_append_percent_decoded(MMAPString * result,
    const char * value)
{
  size_t i;

  for(i = 0 ; value[i] != '\0' ; i ++) {
    if ((value[i] == '%') && (value[i + 1] != '\0') &&
        (value[i + 2] != '\0')) {
      int hi;
      int lo;

      hi = rfc2231_hex_value(value[i + 1]);
      lo = rfc2231_hex_value(value[i + 2]);
      if ((hi >= 0) && (lo >= 0)) {
        if (mmap_string_append_c(result, (char) ((hi << 4) | lo)) == NULL)
          return MAILIMF_ERROR_MEMORY;
        i += 2;
        continue;
      }
    }

    if (mmap_string_append_c(result, value[i]) == NULL)
      return MAILIMF_ERROR_MEMORY;
  }

  return MAILIMF_NO_ERROR;
}

static void rfc2231_name_clear(struct rfc2231_name * info)
{
  if (info->base != NULL)
    free(info->base);
  memset(info, 0, sizeof(* info));
}

static int rfc2231_name_parse(const char * name, struct rfc2231_name * info)
{
  const char * star;
  const char * p;
  size_t base_len;
  int section;

  memset(info, 0, sizeof(* info));

  star = strchr(name, '*');
  if (star == NULL)
    return MAILIMF_NO_ERROR;

  base_len = (size_t) (star - name);
  if (base_len == 0)
    return MAILIMF_NO_ERROR;

  info->base = rfc2231_strndup(name, base_len);
  if (info->base == NULL)
    return MAILIMF_ERROR_MEMORY;

  p = star + 1;
  if (* p == '\0') {
    info->encoded = 1;
    info->valid = 1;
    return MAILIMF_NO_ERROR;
  }

  if (!isdigit((unsigned char) * p))
    return MAILIMF_NO_ERROR;

  section = 0;
  while (isdigit((unsigned char) * p)) {
    int digit;

    digit = * p - '0';
    if (section > (INT_MAX - digit) / 10)
      return MAILIMF_NO_ERROR;
    section = section * 10 + digit;
    p ++;
  }

  info->section = section;
  info->has_section = 1;

  if (* p == '*') {
    info->encoded = 1;
    p ++;
  }

  if (* p != '\0')
    return MAILIMF_NO_ERROR;

  info->valid = 1;
  return MAILIMF_NO_ERROR;
}

int mailmime_rfc2231_parameter_has_base(const char * name,
    const char * base_name)
{
  struct rfc2231_name info;
  int result;
  int r;

  result = strcasecmp(name, base_name) == 0;
  if (result)
    return 1;

  r = rfc2231_name_parse(name, &info);
  if (r != MAILIMF_NO_ERROR)
    return 0;

  result = info.valid && (strcasecmp(info.base, base_name) == 0);
  rfc2231_name_clear(&info);

  return result;
}

static int rfc2231_parse_extended_prefix(const char * value,
    char ** charset, const char ** text)
{
  const char * first_quote;
  const char * second_quote;

  * charset = NULL;
  * text = value;

  first_quote = strchr(value, '\'');
  if (first_quote == NULL)
    return MAILIMF_NO_ERROR;

  second_quote = strchr(first_quote + 1, '\'');
  if (second_quote == NULL)
    return MAILIMF_NO_ERROR;

  * charset = rfc2231_strndup(value, (size_t) (first_quote - value));
  if (* charset == NULL)
    return MAILIMF_ERROR_MEMORY;

  * text = second_quote + 1;
  return MAILIMF_NO_ERROR;
}

static int rfc2231_convert_to_utf8(const char * charset, const char * str,
    size_t length, char ** result)
{
  char * converted;
  int r;

  if ((charset == NULL) || (* charset == '\0')) {
    * result = rfc2231_strndup(str, length);
    if (* result == NULL)
      return MAILIMF_ERROR_MEMORY;
    return MAILIMF_NO_ERROR;
  }

  if ((strcasecmp(charset, "utf-8") == 0) ||
      (strcasecmp(charset, "utf8") == 0) ||
      (strcasecmp(charset, "us-ascii") == 0)) {
    * result = rfc2231_strndup(str, length);
    if (* result == NULL)
      return MAILIMF_ERROR_MEMORY;
    return MAILIMF_NO_ERROR;
  }

  converted = NULL;
  r = charconv("utf-8", charset, str, length, &converted);
  if (r == MAIL_CHARCONV_NO_ERROR) {
    * result = converted;
    return MAILIMF_NO_ERROR;
  }

  * result = rfc2231_strndup(str, length);
  if (* result == NULL)
    return MAILIMF_ERROR_MEMORY;

  return MAILIMF_NO_ERROR;
}

/* Sort a temporary index, never the parameter list itself. Plain parameters
 * participate in grouping so that a decoded extended value replaces them. */
struct rfc2231_slot {
  clistiter * iter;
  struct mailmime_parameter * replacement;
  int remove;
};

struct rfc2231_entry {
  struct mailmime_parameter * param;
  struct rfc2231_name name;
  size_t original_index;
};

static const char * rfc2231_entry_base(const struct rfc2231_entry * entry)
{
  if (entry->name.valid)
    return entry->name.base;
  return entry->param->pa_name;
}

/* Plain names precede single extended names, then numbered sections. */
static int rfc2231_entry_section(const struct rfc2231_entry * entry)
{
  if (!entry->name.valid)
    return -2;
  if (!entry->name.has_section)
    return -1;
  return entry->name.section;
}

static int rfc2231_entry_compare(const struct rfc2231_entry * a,
    const struct rfc2231_entry * b)
{
  int r;
  int a_section;
  int b_section;

  r = strcasecmp(rfc2231_entry_base(a), rfc2231_entry_base(b));
  if (r != 0)
    return r;
  a_section = rfc2231_entry_section(a);
  b_section = rfc2231_entry_section(b);
  if (a_section != b_section)
    return a_section < b_section ? -1 : 1;
  /* Duplicate sections and single extended values: first on the wire wins. */
  if (a->original_index == b->original_index)
    return 0;
  return a->original_index < b->original_index ? -1 : 1;
}

/* Mergesort gives a worst-case O(n log n) bound on comparisons on all
 * supported platforms, unlike the unspecified complexity of C qsort(). */
static void rfc2231_sort(struct rfc2231_entry * entries,
    struct rfc2231_entry * scratch, size_t count)
{
  size_t mid;
  size_t left;
  size_t right;
  size_t out;

  if (count < 2)
    return;
  mid = count / 2;
  rfc2231_sort(entries, scratch, mid);
  rfc2231_sort(entries + mid, scratch + mid, count - mid);
  if (rfc2231_entry_compare(entries + mid - 1, entries + mid) <= 0)
    return;
  left = 0;
  right = mid;
  for(out = 0 ; out < count ; out ++) {
    if (right == count || (left < mid &&
          rfc2231_entry_compare(entries + left, entries + right) <= 0))
      scratch[out] = entries[left ++];
    else
      scratch[out] = entries[right ++];
  }
  memcpy(entries, scratch, count * sizeof(* entries));
}

static int rfc2231_decode_continuation(
    struct rfc2231_entry * entries, size_t count, char ** result)
{
  MMAPString * decoded;
  char * charset;
  int found;
  int section;
  size_t i;
  int r;

  decoded = mmap_string_new("");
  if (decoded == NULL)
    return MAILIMF_ERROR_MEMORY;

  charset = NULL;
  found = 0;

  i = 0;
  for(section = 0 ; i < count ; ) {
    struct mailmime_parameter * param;
    const char * value;
    int encoded;

    if (entries[i].name.section != section)
      break;
    param = entries[i].param;
    encoded = entries[i].name.encoded;
    /* Ignore later duplicates of this section. */
    do {
      i ++;
    } while (i < count && entries[i].name.section == section);

    found = 1;
    value = param->pa_value;

    if ((section == 0) && encoded) {
      const char * text;

      r = rfc2231_parse_extended_prefix(value, &charset, &text);
      if (r != MAILIMF_NO_ERROR)
        goto err;
      value = text;
    }

    if (encoded)
      r = rfc2231_append_percent_decoded(decoded, value);
    else if (mmap_string_append(decoded, value) != NULL)
      r = MAILIMF_NO_ERROR;
    else
      r = MAILIMF_ERROR_MEMORY;

    if (r != MAILIMF_NO_ERROR)
      goto err;
    if (section == INT_MAX)
      break;
    section ++;
  }

  if (!found) {
    mmap_string_free(decoded);
    return MAILIMF_ERROR_PARSE;
  }

  r = rfc2231_convert_to_utf8(charset, decoded->str, decoded->len, result);
  if (r != MAILIMF_NO_ERROR)
    goto err;

  if (charset != NULL)
    free(charset);
  mmap_string_free(decoded);

  return MAILIMF_NO_ERROR;

 err:
  if (charset != NULL)
    free(charset);
  mmap_string_free(decoded);
  return r;
}

static int rfc2231_decode_single_extended(struct mailmime_parameter * param,
    char ** result)
{
  MMAPString * decoded;
  char * charset;
  const char * text;
  int r;

  decoded = mmap_string_new("");
  if (decoded == NULL)
    return MAILIMF_ERROR_MEMORY;

  charset = NULL;
  r = rfc2231_parse_extended_prefix(param->pa_value, &charset, &text);
  if (r != MAILIMF_NO_ERROR)
    goto err;

  r = rfc2231_append_percent_decoded(decoded, text);
  if (r != MAILIMF_NO_ERROR)
    goto err;

  r = rfc2231_convert_to_utf8(charset, decoded->str, decoded->len, result);
  if (r != MAILIMF_NO_ERROR)
    goto err;

  if (charset != NULL)
    free(charset);
  mmap_string_free(decoded);

  return MAILIMF_NO_ERROR;

 err:
  if (charset != NULL)
    free(charset);
  mmap_string_free(decoded);
  return r;
}

/* Decode one sorted group, preserving the contiguous-prefix and fallback
 * rules. The group contains no malformed extended names. */
static int rfc2231_decode_group(struct rfc2231_entry * entries,
    size_t count, char ** result)
{
  struct mailmime_parameter * single;
  size_t i;

  single = NULL;
  for(i = 0 ; i < count ; i ++) {
    int section;

    section = rfc2231_entry_section(entries + i);
    if (section == -1 && single == NULL)
      single = entries[i].param;
    if (section >= 0) {
      if (section == 0)
        return rfc2231_decode_continuation(entries + i, count - i, result);
      break;
    }
  }
  if (single != NULL)
    return rfc2231_decode_single_extended(single, result);
  return MAILIMF_ERROR_PARSE;
}

int mailmime_rfc2231_normalize_parameters(
    clist /* struct mailmime_parameter * */ * parameters)
{
  struct rfc2231_entry * entries;
  struct rfc2231_entry * scratch;
  struct rfc2231_slot * slots;
  clist * replacements;
  clistiter * cur;
  size_t count;
  size_t used;
  size_t i;
  int res;

  /* Avoid temporary allocations for the common non-RFC-2231 case. */
  for(cur = clist_begin(parameters) ; cur != NULL ; cur = clist_next(cur)) {
    struct mailmime_parameter * param;

    param = clist_content(cur);
    if (strchr(param->pa_name, '*') != NULL)
      break;
  }
  if (cur == NULL)
    return MAILIMF_NO_ERROR;

  count = (size_t) clist_count(parameters);
  if (count > (size_t) -1 / sizeof(* entries) ||
      count > (size_t) -1 / sizeof(* slots))
    return MAILIMF_ERROR_MEMORY;
  entries = malloc(count * sizeof(* entries));
  scratch = malloc(count * sizeof(* scratch));
  slots = calloc(count, sizeof(* slots));
  replacements = clist_new();
  used = 0;
  res = MAILIMF_ERROR_MEMORY;
  if (entries == NULL || scratch == NULL || slots == NULL ||
      replacements == NULL)
    goto cleanup;

  i = 0;
  for(cur = clist_begin(parameters) ; cur != NULL ; cur = clist_next(cur), i ++) {
    struct mailmime_parameter * param;
    struct rfc2231_entry * entry;

    param = clist_content(cur);
    slots[i].iter = cur;
    entry = entries + used;
    res = rfc2231_name_parse(param->pa_name, &entry->name);
    if (res != MAILIMF_NO_ERROR) {
      rfc2231_name_clear(&entry->name);
      goto cleanup;
    }
    /* Invalid starred names are never removed by a successful group. */
    if (!entry->name.valid && strchr(param->pa_name, '*') != NULL) {
      rfc2231_name_clear(&entry->name);
      continue;
    }
    entry->param = param;
    entry->original_index = i;
    used ++;
  }
  rfc2231_sort(entries, scratch, used);

  /* Group members are contiguous after sorting. Decode once per base and
   * remember the first valid extended occurrence for output order/case. */
  for(i = 0 ; i < used ; ) {
    size_t end;
    size_t j;
    size_t first;
    char * value;
    char * name;
    struct mailmime_parameter * replacement;

    end = i + 1;
    while (end < used && strcasecmp(rfc2231_entry_base(entries + i),
          rfc2231_entry_base(entries + end)) == 0)
      end ++;
    first = used; /* replaced below by a sorted-array index */
    for(j = i ; j < end ; j ++) {
      if (entries[j].name.valid && (first == used ||
            entries[j].original_index < entries[first].original_index))
        first = j;
    }
    if (first == used) {
      i = end;
      continue;
    }
    res = rfc2231_decode_group(entries + i, end - i, &value);
    if (res == MAILIMF_ERROR_PARSE) {
      i = end;
      continue;
    }
    if (res != MAILIMF_NO_ERROR)
      goto cleanup;
    name = strdup(entries[first].name.base);
    if (name == NULL) {
      free(value);
      res = MAILIMF_ERROR_MEMORY;
      goto cleanup;
    }
    replacement = mailmime_parameter_new(name, value);
    if (replacement == NULL) {
      free(name);
      free(value);
      res = MAILIMF_ERROR_MEMORY;
      goto cleanup;
    }
    slots[entries[first].original_index].replacement = replacement;
    for(j = i ; j < end ; j ++)
      slots[entries[j].original_index].remove = 1;
    i = end;
  }

  /* Allocate all new list nodes before mutating the caller's list. */
  for(i = 0 ; i < count ; i ++) {
    if (slots[i].replacement != NULL) {
      if (clist_append(replacements, slots[i].replacement) < 0) {
        res = MAILIMF_ERROR_MEMORY;
        goto cleanup;
      }
      slots[i].replacement = NULL;
    }
  }
  for(i = 0 ; i < count ; i ++) {
    if (slots[i].remove) {
      struct mailmime_parameter * param;

      param = clist_content(slots[i].iter);
      clist_delete(parameters, slots[i].iter);
      mailmime_parameter_free(param);
    }
  }
  clist_concat(parameters, replacements);
  res = MAILIMF_NO_ERROR;

 cleanup:
  for(i = 0 ; i < used ; i ++)
    rfc2231_name_clear(&entries[i].name);
  if (slots != NULL) {
    for(i = 0 ; i < count ; i ++) {
      if (slots[i].replacement != NULL)
        mailmime_parameter_free(slots[i].replacement);
    }
  }
  if (replacements != NULL) {
    clist_foreach(replacements, rfc2231_free_parameter, NULL);
    clist_free(replacements);
  }
  free(slots);
  free(scratch);
  free(entries);
  return res;
}

static int rfc2231_disposition_append_parameter(
    clist /* struct mailmime_parameter * */ * parameters,
    const char * name, const char * value)
{
  char * dup_name;
  char * dup_value;
  struct mailmime_parameter * param;
  int r;

  dup_name = strdup(name);
  if (dup_name == NULL)
    return MAILIMF_ERROR_MEMORY;

  dup_value = strdup(value);
  if (dup_value == NULL) {
    free(dup_name);
    return MAILIMF_ERROR_MEMORY;
  }

  param = mailmime_parameter_new(dup_name, dup_value);
  if (param == NULL) {
    free(dup_name);
    free(dup_value);
    return MAILIMF_ERROR_MEMORY;
  }

  r = clist_append(parameters, param);
  if (r < 0) {
    mailmime_parameter_free(param);
    return MAILIMF_ERROR_MEMORY;
  }

  return MAILIMF_NO_ERROR;
}

static char * rfc2231_find_parameter_value(
    clist /* struct mailmime_parameter * */ * parameters,
    const char * name)
{
  clistiter * cur;
  char * result;

  result = NULL;
  for(cur = clist_begin(parameters) ; cur != NULL ; cur = clist_next(cur)) {
    struct mailmime_parameter * param;

    param = clist_content(cur);
    if (strcasecmp(param->pa_name, name) == 0)
      result = param->pa_value;
  }

  return result;
}

static int rfc2231_disposition_has_rfc2231_filename(
    clist /* struct mailmime_disposition_parm * */ * parameters)
{
  clistiter * cur;

  for(cur = clist_begin(parameters) ; cur != NULL ; cur = clist_next(cur)) {
    struct mailmime_disposition_parm * dsp_param;

    dsp_param = clist_content(cur);
    if (dsp_param->pa_type == MAILMIME_DISPOSITION_PARM_PARAMETER) {
      struct rfc2231_name info;
      int r;
      int result;

      r = rfc2231_name_parse(dsp_param->pa_data.pa_parameter->pa_name, &info);
      if (r != MAILIMF_NO_ERROR)
        return 0;

      result = info.valid && (strcasecmp(info.base, "filename") == 0);
      rfc2231_name_clear(&info);
      if (result)
        return 1;
    }
  }

  return 0;
}

static void rfc2231_disposition_remove_filename(
    clist /* struct mailmime_disposition_parm * */ * parameters)
{
  clistiter * cur;

  for(cur = clist_begin(parameters) ; cur != NULL ; ) {
    struct mailmime_disposition_parm * dsp_param;
    int remove_param;

    dsp_param = clist_content(cur);
    remove_param = dsp_param->pa_type == MAILMIME_DISPOSITION_PARM_FILENAME;
    if (dsp_param->pa_type == MAILMIME_DISPOSITION_PARM_PARAMETER) {
      remove_param = mailmime_rfc2231_parameter_has_base(
          dsp_param->pa_data.pa_parameter->pa_name, "filename");
    }

    if (remove_param) {
      cur = clist_delete(parameters, cur);
      mailmime_disposition_parm_free(dsp_param);
    }
    else
      cur = clist_next(cur);
  }
}

int mailmime_rfc2231_normalize_disposition_parameters(
    clist /* struct mailmime_disposition_parm * */ * parameters)
{
  clist /* struct mailmime_parameter * */ * raw_parameters;
  clistiter * cur;
  char * filename;
  char * filename_dup;
  struct mailmime_disposition_parm * filename_param;
  int r;
  int res;

  if (!rfc2231_disposition_has_rfc2231_filename(parameters))
    return MAILIMF_NO_ERROR;

  raw_parameters = clist_new();
  if (raw_parameters == NULL)
    return MAILIMF_ERROR_MEMORY;

  for(cur = clist_begin(parameters) ; cur != NULL ; cur = clist_next(cur)) {
    struct mailmime_disposition_parm * dsp_param;

    dsp_param = clist_content(cur);
    switch (dsp_param->pa_type) {
    case MAILMIME_DISPOSITION_PARM_FILENAME:
      r = rfc2231_disposition_append_parameter(raw_parameters, "filename",
          dsp_param->pa_data.pa_filename);
      break;

    case MAILMIME_DISPOSITION_PARM_PARAMETER:
      r = rfc2231_disposition_append_parameter(raw_parameters,
          dsp_param->pa_data.pa_parameter->pa_name,
          dsp_param->pa_data.pa_parameter->pa_value);
      break;

    default:
      r = MAILIMF_NO_ERROR;
      break;
    }

    if (r != MAILIMF_NO_ERROR) {
      res = r;
      goto free_raw;
    }
  }

  r = mailmime_rfc2231_normalize_parameters(raw_parameters);
  if (r != MAILIMF_NO_ERROR) {
    res = r;
    goto free_raw;
  }

  filename = rfc2231_find_parameter_value(raw_parameters, "filename");
  if (filename == NULL) {
    res = MAILIMF_NO_ERROR;
    goto free_raw;
  }

  filename_dup = strdup(filename);
  if (filename_dup == NULL) {
    res = MAILIMF_ERROR_MEMORY;
    goto free_raw;
  }

  filename_param = mailmime_disposition_parm_new(
      MAILMIME_DISPOSITION_PARM_FILENAME, filename_dup, NULL, NULL, NULL,
      0, NULL);
  if (filename_param == NULL) {
    free(filename_dup);
    res = MAILIMF_ERROR_MEMORY;
    goto free_raw;
  }

  rfc2231_disposition_remove_filename(parameters);

  r = clist_append(parameters, filename_param);
  if (r < 0) {
    mailmime_disposition_parm_free(filename_param);
    res = MAILIMF_ERROR_MEMORY;
    goto free_raw;
  }

  res = MAILIMF_NO_ERROR;

 free_raw:
  clist_foreach(raw_parameters, rfc2231_free_parameter, NULL);
  clist_free(raw_parameters);
  return res;
}
