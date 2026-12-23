#ifndef UPDATE_REQUEST_H
#define UPDATE_REQUEST_H

#include <stdint.h>

// Decisions of the update routes that need no hardware. Pure: no Arduino, no
// server headers, tested in test/test_updaterequest.

// True when the request body is one WebServer parses as a file upload. Any
// other body carries no file.
bool isMultipartUpload(const char* contentType);

enum class UploadOutcome
{
    Installed, // a file arrived, was accepted and will boot next
    NoFile,    // the request carried no file
    Failed,    // a file arrived but was not installed
};

/**
 * What a finished POST /update amounts to. Only Installed may report success
 * and reboot.
 * @param contentType Content-Type header, null or "" when absent
 * @param installed   an upload was finalized
 * @param error       upload error, null or "" when there was none
 */
UploadOutcome uploadOutcome(const char* contentType, bool installed, const char* error);

/** Upload state of one request: takes its first file only. */
class UploadState
{
  public:
    /** Start a request with no file and no result. */
    void beginRequest()
    {
        file = File::None;
        done = false;
    }

    /**
     * Whether an upload event belongs to the first file of the request.
     * @param fileStart the event starts a file
     */
    bool takes(bool fileStart);

    void setInstalled()
    {
        done = true;
    }

    bool installed() const
    {
        return done;
    }

  private:
    enum class File
    {
        None,
        First,
        Later,
    };
    File file = File::None;
    bool done = false;
};

// How long GET /check-update answers from the last result.
static constexpr uint32_t UPDATE_CHECK_INTERVAL_MS = 5UL * 60UL * 1000UL;

/**
 * Whether GET /check-update asks GitHub now or repeats the last result. Asking
 * blocks the web server for seconds, so only the device's own page always does.
 * @param fromOwnPage the request carries the header the update page sends
 * @param haveResult  there is a last result
 * @param ageMs       age of that result
 */
bool updateCheckDue(bool fromOwnPage, bool haveResult, uint32_t ageMs);

#endif // UPDATE_REQUEST_H
