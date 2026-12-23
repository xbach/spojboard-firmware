// How the update routes answer: what a finished upload request amounts to, and
// when an update check asks GitHub again.
#include <unity.h>

#include "../../src/network/UpdateRequest.h"
#include "../../src/network/UpdateRequest.cpp"

#define OUTCOME(want, got) TEST_ASSERT_EQUAL_INT((int)UploadOutcome::want, (int)(got))

void test_only_a_multipart_body_carries_a_file(void)
{
    TEST_ASSERT_TRUE(isMultipartUpload("multipart/form-data; boundary=----x"));

    TEST_ASSERT_FALSE(isMultipartUpload(nullptr));
    TEST_ASSERT_FALSE(isMultipartUpload(""));
    TEST_ASSERT_FALSE(isMultipartUpload("multipart"));
    TEST_ASSERT_FALSE(isMultipartUpload("application/octet-stream"));
    TEST_ASSERT_FALSE(isMultipartUpload("application/x-www-form-urlencoded"));
    TEST_ASSERT_FALSE(isMultipartUpload("text/plain; multipart/form-data"));
    // WebServer compares case-sensitively, so this must agree with it.
    TEST_ASSERT_FALSE(isMultipartUpload("Multipart/form-data; boundary=x"));
}

void test_an_installed_upload_is_a_success(void)
{
    OUTCOME(Installed, uploadOutcome("multipart/form-data; boundary=x", true, ""));
    OUTCOME(Installed, uploadOutcome("multipart/form-data; boundary=x", true, nullptr));
}

void test_a_request_without_a_file_is_not_a_success(void)
{
    OUTCOME(NoFile, uploadOutcome("multipart/form-data; boundary=x", false, ""));
    OUTCOME(NoFile, uploadOutcome("application/octet-stream", false, ""));
    OUTCOME(NoFile, uploadOutcome("", false, nullptr));
    // Whatever an earlier upload left behind does not belong to this request.
    OUTCOME(NoFile, uploadOutcome("application/octet-stream", true, ""));
    OUTCOME(NoFile, uploadOutcome("application/octet-stream", false, "Upload aborted"));
}

void test_an_error_is_never_a_success(void)
{
    OUTCOME(Failed, uploadOutcome("multipart/form-data; boundary=x", false, "Failed to write OTA data"));
    OUTCOME(Failed, uploadOutcome("multipart/form-data; boundary=x", true, "Failed to write OTA data"));
}

void test_a_new_request_starts_without_a_result(void)
{
    UploadState state;
    TEST_ASSERT_FALSE(state.installed());
    TEST_ASSERT_TRUE(state.takes(true));
    state.setInstalled();
    TEST_ASSERT_TRUE(state.installed());

    state.beginRequest();
    TEST_ASSERT_FALSE(state.installed());
    TEST_ASSERT_TRUE(state.takes(true));
}

void test_only_the_first_file_of_a_request_is_taken(void)
{
    UploadState state;
    TEST_ASSERT_TRUE(state.takes(true));  // first file starts
    TEST_ASSERT_TRUE(state.takes(false)); // its data
    TEST_ASSERT_TRUE(state.takes(false)); // its end
    state.setInstalled();
    for (int file = 0; file < 300; file++)
    {
        TEST_ASSERT_FALSE(state.takes(true));
        TEST_ASSERT_FALSE(state.takes(false));
    }
    TEST_ASSERT_TRUE(state.installed()); // the first file's result stands
}

void test_data_without_a_file_is_not_taken(void)
{
    UploadState state;
    TEST_ASSERT_FALSE(state.takes(false));
}

void test_the_devices_own_page_always_gets_a_fresh_check(void)
{
    TEST_ASSERT_TRUE(updateCheckDue(true, true, 0));
    TEST_ASSERT_TRUE(updateCheckDue(true, false, 0));
}

void test_other_clients_get_the_last_result_for_a_while(void)
{
    TEST_ASSERT_TRUE(updateCheckDue(false, false, 0)); // nothing to answer with yet
    TEST_ASSERT_FALSE(updateCheckDue(false, true, 0));
    TEST_ASSERT_FALSE(updateCheckDue(false, true, UPDATE_CHECK_INTERVAL_MS - 1));
    TEST_ASSERT_TRUE(updateCheckDue(false, true, UPDATE_CHECK_INTERVAL_MS));
}

int main(int, char**)
{
    UNITY_BEGIN();
    RUN_TEST(test_only_a_multipart_body_carries_a_file);
    RUN_TEST(test_an_installed_upload_is_a_success);
    RUN_TEST(test_a_request_without_a_file_is_not_a_success);
    RUN_TEST(test_an_error_is_never_a_success);
    RUN_TEST(test_a_new_request_starts_without_a_result);
    RUN_TEST(test_only_the_first_file_of_a_request_is_taken);
    RUN_TEST(test_data_without_a_file_is_not_taken);
    RUN_TEST(test_the_devices_own_page_always_gets_a_fresh_check);
    RUN_TEST(test_other_clients_get_the_last_result_for_a_while);
    return UNITY_END();
}
