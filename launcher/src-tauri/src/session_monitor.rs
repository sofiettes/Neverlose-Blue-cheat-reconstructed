//! Session decisions, separated from Windows process polling so failure order
//! and grace periods can be tested without starting the launcher or a game.

use std::time::Duration;

const GAME_CLOSE_GRACE: Duration = Duration::from_millis(800);
const GAME_START_GRACE: Duration = Duration::from_secs(5);

#[derive(Debug, PartialEq, Eq)]
pub(crate) enum MonitorEvent {
    Continue,
    GameSeen,
    GameClosed,
}

#[derive(Default)]
pub(crate) struct SessionMonitor {
    seen_game: bool,
    absent_since: Option<Duration>,
    injector_completed_at: Option<Duration>,
}

impl SessionMonitor {
    pub(crate) fn update(
        &mut self,
        elapsed: Duration,
        game_running: bool,
        injector_exit: Option<Result<(), String>>,
    ) -> Result<MonitorEvent, String> {
        // Child failure matters even if the game was already running or appeared
        // before the owned launch operation finished.
        if let Some(result) = injector_exit {
            result?;
            self.injector_completed_at.get_or_insert(elapsed);
        }

        if game_running {
            self.absent_since = None;
            if !self.seen_game {
                self.seen_game = true;
                return Ok(MonitorEvent::GameSeen);
            }
        } else if self.seen_game {
            let since = self.absent_since.get_or_insert(elapsed);
            if elapsed.saturating_sub(*since) > GAME_CLOSE_GRACE {
                return Ok(MonitorEvent::GameClosed);
            }
        } else if self
            .injector_completed_at
            .is_some_and(|since| elapsed.saturating_sub(since) > GAME_START_GRACE)
        {
            return Err("The injector closed without a running game.".into());
        }

        Ok(MonitorEvent::Continue)
    }
}

#[cfg(test)]
mod tests {
    use super::{MonitorEvent, SessionMonitor};
    use std::time::Duration;

    fn ms(value: u64) -> Duration {
        Duration::from_millis(value)
    }

    #[test]
    fn reports_child_failure_when_game_was_already_running() {
        let mut monitor = SessionMonitor::default();
        assert_eq!(
            monitor.update(ms(0), true, None),
            Ok(MonitorEvent::GameSeen)
        );
        assert_eq!(
            monitor.update(ms(100), true, Some(Err("launch failed".into()))),
            Err("launch failed".into())
        );
    }

    #[test]
    fn reports_child_failure_after_the_game_appears() {
        let mut monitor = SessionMonitor::default();
        assert_eq!(
            monitor.update(ms(0), false, None),
            Ok(MonitorEvent::Continue)
        );
        assert_eq!(
            monitor.update(ms(100), true, None),
            Ok(MonitorEvent::GameSeen)
        );
        assert_eq!(
            monitor.update(ms(200), true, Some(Err("launch failed".into()))),
            Err("launch failed".into())
        );
    }

    #[test]
    fn simultaneous_game_detection_does_not_hide_child_failure() {
        let mut monitor = SessionMonitor::default();
        assert_eq!(
            monitor.update(ms(0), true, Some(Err("launch failed".into()))),
            Err("launch failed".into())
        );
    }

    #[test]
    fn successful_child_can_be_followed_by_delayed_game_start() {
        let mut monitor = SessionMonitor::default();
        assert_eq!(
            monitor.update(ms(0), false, Some(Ok(()))),
            Ok(MonitorEvent::Continue)
        );
        assert_eq!(
            monitor.update(ms(5000), false, None),
            Ok(MonitorEvent::Continue)
        );
        assert_eq!(
            monitor.update(ms(5001), true, None),
            Ok(MonitorEvent::GameSeen)
        );
        assert_eq!(
            monitor.update(ms(9000), true, None),
            Ok(MonitorEvent::Continue)
        );
    }

    #[test]
    fn missing_game_times_out_after_successful_child_completion() {
        let mut monitor = SessionMonitor::default();
        monitor.update(ms(100), false, Some(Ok(()))).unwrap();
        assert_eq!(
            monitor.update(ms(5100), false, None),
            Ok(MonitorEvent::Continue)
        );
        assert_eq!(
            monitor.update(ms(5101), false, None),
            Err("The injector closed without a running game.".into())
        );
    }

    #[test]
    fn repeated_completed_status_does_not_restart_the_timeout() {
        let mut monitor = SessionMonitor::default();
        monitor.update(ms(0), false, Some(Ok(()))).unwrap();
        monitor.update(ms(4900), false, Some(Ok(()))).unwrap();
        assert!(monitor.update(ms(5001), false, Some(Ok(()))).is_err());
    }

    #[test]
    fn transient_game_absence_resets_when_the_game_returns() {
        let mut monitor = SessionMonitor::default();
        monitor.update(ms(0), true, None).unwrap();
        assert_eq!(
            monitor.update(ms(100), false, None),
            Ok(MonitorEvent::Continue)
        );
        assert_eq!(
            monitor.update(ms(800), true, None),
            Ok(MonitorEvent::Continue)
        );
        assert_eq!(
            monitor.update(ms(900), false, None),
            Ok(MonitorEvent::Continue)
        );
        assert_eq!(
            monitor.update(ms(1700), false, None),
            Ok(MonitorEvent::Continue)
        );
        assert_eq!(
            monitor.update(ms(1701), false, None),
            Ok(MonitorEvent::GameClosed)
        );
    }

    #[test]
    fn completed_child_does_not_end_an_active_game_session() {
        let mut monitor = SessionMonitor::default();
        monitor.update(ms(0), true, Some(Ok(()))).unwrap();
        assert_eq!(
            monitor.update(ms(6000), true, Some(Ok(()))),
            Ok(MonitorEvent::Continue)
        );
        assert_eq!(
            monitor.update(ms(6100), false, None),
            Ok(MonitorEvent::Continue)
        );
        assert_eq!(
            monitor.update(ms(6901), false, None),
            Ok(MonitorEvent::GameClosed)
        );
    }
}
