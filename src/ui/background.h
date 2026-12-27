#ifndef MULCIBER_UI_BACKGROUND_H_
#define MULCIBER_UI_BACKGROUND_H_

#include <QFuture>
#include <QObject>
#include <QPromise>
#include <QThreadPool>
#include <memory>
#include <utility>

namespace mulciber {

// Runs `calculate` on another thread, and then `receive` with the result on this one, unless
// `owner` is gone by then.
template <typename Result, typename Calculate, typename Receive>
void RunInBackground(QObject* owner, Calculate calculate, Receive receive) {
  auto promise = std::make_shared<QPromise<Result>>();
  promise->future().then(owner, std::move(receive));
  promise->start();
  QThreadPool::globalInstance()->start([promise, calculate = std::move(calculate)] {
    promise->addResult(calculate());
    promise->finish();
  });
}

}  // namespace mulciber

#endif  // MULCIBER_UI_BACKGROUND_H_
