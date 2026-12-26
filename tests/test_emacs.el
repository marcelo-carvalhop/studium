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

(ert-deftest studium-dictionary-buffer-insertion ()
  (with-temp-buffer
    (let ((item '((id . "cite:silva2024") (chave . "silva2024")
                  (inserivel . t) (insercao . "[cite:@silva2024]"))))
      (insert "Texto ")
      (studium--insert-dictionary-item item "p. 42")
      (should (equal (buffer-string) "Texto [cite:@silva2024, p. 42]"))
      (should (buffer-modified-p))
      (should-error (studium--insert-dictionary-item item "linha]")))))

(ert-deftest studium-dictionary-completion-context ()
  (with-temp-buffer
    (setq-local studium-project "tcc")
    (insert "Texto [cite:@sil")
    (cl-letf (((symbol-function 'studium--dictionary)
               (lambda (&rest args)
                 (should (equal args '("sil" "--tipo" "chaves")))
                 '(((chave . "silva2024") (ano . "2024") (titulo . "Rede"))))))
      (should (member "silva2024" (nth 2 (studium-complete-citation)))))
    (erase-buffer)
    (insert "nome@example.org")
    (should-not (studium-complete-citation))))

;;; test_emacs.el ends here
