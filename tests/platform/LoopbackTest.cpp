// The loopback listener of the browser sign-in: a request on 127.0.0.1 is read and answered, a wait
// ends when its time is up or it is cancelled.
#include <gtest/gtest.h>

#include <future>
#include <thread>

#include "platform/Http.h"
#include "platform/Loopback.h"

namespace {

TEST(Loopback, BrowserComesBack) {
  std::string why;
  auto listener = rr3::platform::loopback(why);
  ASSERT_TRUE(listener) << why;
  ASSERT_GT(listener->port(), 0);
  auto browser = std::async(std::launch::async, [port = listener->port()] {
    rr3::platform::HttpRequest request;
    request.url = "http://127.0.0.1:" + std::to_string(port) + "/callback?code=c&state=s";
    std::string failed;
    return rr3::platform::http(request, failed);
  });
  auto target = listener->next(std::chrono::seconds(5));
  ASSERT_TRUE(target);
  EXPECT_EQ(*target, "/callback?code=c&state=s");
  listener->answer(200, "<p>You can close this tab</p>");
  auto reply = browser.get();
  ASSERT_TRUE(reply);
  EXPECT_EQ(reply->status, 200);
  EXPECT_EQ(std::string(reply->body.begin(), reply->body.end()), "<p>You can close this tab</p>");
}

TEST(Loopback, WaitEndsOnTimeAndOnCancel) {
  std::string why;
  auto listener = rr3::platform::loopback(why);
  ASSERT_TRUE(listener) << why;
  EXPECT_FALSE(listener->next(std::chrono::milliseconds(200)));
  std::thread canceller([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    listener->cancel();
  });
  auto started = std::chrono::steady_clock::now();
  EXPECT_FALSE(listener->next(std::chrono::minutes(5)));
  EXPECT_LT(std::chrono::steady_clock::now() - started, std::chrono::seconds(5));
  canceller.join();
}

}  // namespace
