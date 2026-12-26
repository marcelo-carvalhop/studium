;;; test_emacs.el --- Non-blocking Studium modeline regression  -*- lexical-binding: t; -*-

(require 'ert)
(require 'cl-lib)
(require 'studium)

(defun studium-test--wait-record ()
  (let ((deadline (+ (float-time) 8)))
    (while (and studium--record-process (< (float-time) deadline))
      (accept-process-output nil 0.05))
    (should-not studium--record-process)))

(defmacro studium-test--with-command (body &rest forms)
  (declare (indent 1))
  `(let ((program (make-temp-file "studium-emacs-")))
     (unwind-protect
         (progn
           (with-temp-file program (insert "#!/bin/sh\n" ,body "\n"))
           (set-file-modes program #o700)
           (cl-letf (((symbol-function 'studium--binary) (lambda () program)))
             (with-temp-buffer
               (setq-local studium-mode t)
               (setq-local studium-project "can")
               (setq-local studium-root default-directory)
               (unwind-protect (progn ,@forms) (studium--cancel-record)))))
       (delete-file program))))

(ert-deftest studium-modeline-no-io ()
  (with-temp-buffer
    (setq-local studium-project "can")
    (cl-letf (((symbol-function 'studium--call) (lambda (&rest _) (ert-fail "Synchronous query")))
              ((symbol-function 'make-process) (lambda (&rest _) (ert-fail "Redisplay launched a process"))))
      (dotimes (_ 100) (should (equal (studium-mode-line) " can")))
      (setq-local studium--record '((id . "can") (days_left . 12)))
      (should (equal (studium-mode-line) " can 12 dias")))))

(ert-deftest studium-modeline-async-success ()
  (studium-test--with-command "sleep 1; printf '%s\\n' '{\"id\":\"can\",\"days_left\":12}'"
    (studium--refresh-record)
    (should (process-live-p studium--record-process))
    (should (equal (studium-mode-line) " can"))
    (insert "O editor continua a aceitar texto.")
    (should (equal (buffer-string) "O editor continua a aceitar texto."))
    (studium-test--wait-record)
    (should (equal (studium-mode-line) " can 12 dias"))))

(ert-deftest studium-modeline-failure-does-not-retry ()
  (studium-test--with-command "echo erro >&2; exit 1"
    (studium--refresh-record)
    (studium-test--wait-record)
    (dotimes (_ 100) (should (equal (studium-mode-line) " can")))
    (should-not studium--record-process)))

(ert-deftest studium-modeline-timeout ()
  (studium-test--with-command "exec sleep 30"
    (let ((studium--record-timeout 0.15))
      (studium--refresh-record)
      (should (process-live-p studium--record-process))
      (studium-test--wait-record)
      (should (equal (studium-mode-line) " can")))))

(ert-deftest studium-modeline-mode-disabled-cancels ()
  (studium-test--with-command "exec sleep 30"
    (studium--refresh-record)
    (let ((process studium--record-process))
      (studium-mode -1)
      (should-not (process-live-p process))
      (should-not studium--record-process))))

;;; test_emacs.el ends here
