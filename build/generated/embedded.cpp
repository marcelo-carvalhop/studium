#include "embedded.hpp"
namespace studium::embedded {
const File kFiles[] = {
{"editors/emacs/studium-autoloads.el", std::string_view(R"STUDIUM~(;;; studium-autoloads.el --- Carga automática  -*- lexical-binding: t; -*-

;; O Emacs lê este arquivo ao iniciar, por estar no diretório de pacotes.
;; O restante só é carregado quando um documento do Studium é aberto.

;;; Code:

(let ((directory (file-name-directory (or load-file-name buffer-file-name))))
  (add-to-list 'load-path (directory-file-name directory))
  (add-to-list 'custom-theme-load-path directory))

(autoload 'global-studium-mode "studium" "Reconhece os documentos dos projetos do Studium." t)
(autoload 'studium-maybe-enable "studium" nil nil)
(autoload 'studium-go "studium" "Abre um documento ou uma entrada da agenda pelo nome." t)
(autoload 'studium-panel "studium" "Abre o painel do Studium." t)
(autoload 'studium-agenda "studium" "Mostra a agenda do Org para o projeto." t)

(defun studium--detect ()
  "Carrega o Studium na primeira vez que um documento de projeto é aberto."
  (when (and buffer-file-name (string-match-p "/Proiecta/[a-z0-9-]+/" buffer-file-name))
    (remove-hook 'find-file-hook #'studium--detect)
    (require 'studium)))
(add-hook 'find-file-hook #'studium--detect)

(provide 'studium-autoloads)
;;; studium-autoloads.el ends here
)STUDIUM~")},
{"editors/emacs/studium-pkg.el", std::string_view(R"STUDIUM~(;;; -*- no-byte-compile: t -*-
(define-package "studium" "0.4.1" "Pesquisa acadêmica com o Studium" '((emacs "27.1")))
)STUDIUM~")},
{"editors/emacs/studium-theme.el", std::string_view(R"STUDIUM~(;;; studium-theme.el --- As cores do painel do Studium  -*- lexical-binding: t; -*-

;;; Commentary:
;; As mesmas cores e os mesmos significados do painel (docs/DESIGN.md, seção 3).
;; Os valores vêm de src/ui/theme.cpp; o teste "tokens" acusa qualquer diferença.

;;; Code:

(deftheme studium "Gruvbox escuro, com os papéis de cor do Studium.")

(let ((class '((class color) (min-colors 256)))
      (tela "#1d2021") (faixa "#282828") (campo "#32302f") (selecao "#3c3836")
      (fio "#504945") (tenue "#665c54") (discreto "#928374") (rotulo "#a89984")
      (texto "#ebdbb2") (forte "#fbf1c7") (foco "#fabd2f") (vinculo "#83a598")
      (registro "#8ec07c") (concluido "#b8bb26") (atencao "#fe8019") (prazo "#fb4934") (citacao "#d3869b"))
  (custom-theme-set-faces
   'studium
   `(default ((,class (:foreground ,texto :background ,tela))))
   `(cursor ((,class (:background ,foco))))
   `(region ((,class (:background ,selecao :extend t))))
   `(highlight ((,class (:background ,selecao))))
   `(hl-line ((,class (:background ,faixa :extend t))))
   `(fringe ((,class (:foreground ,tenue :background ,tela))))
   `(vertical-border ((,class (:foreground ,fio))))
   `(shadow ((,class (:foreground ,discreto))))
   `(minibuffer-prompt ((,class (:foreground ,foco))))
   `(mode-line ((,class (:foreground ,texto :background ,faixa :box nil))))
   `(mode-line-inactive ((,class (:foreground ,discreto :background ,faixa :box nil))))
   `(mode-line-buffer-id ((,class (:weight bold))))
   `(menu ((,class (:foreground ,rotulo :background ,faixa :inverse-video nil))))
   `(tty-menu-enabled-face ((,class (:foreground ,texto :background ,faixa))))
   `(tty-menu-disabled-face ((,class (:foreground ,discreto :background ,faixa))))
   `(tty-menu-selected-face ((,class (:foreground ,forte :background ,selecao))))
   `(header-line ((,class (:foreground ,rotulo :background ,faixa))))
   `(line-number ((,class (:foreground ,tenue))))
   `(line-number-current-line ((,class (:foreground ,foco))))
   `(isearch ((,class (:foreground ,tela :background ,foco))))
   `(lazy-highlight ((,class (:foreground ,foco :background ,selecao))))
   `(match ((,class (:foreground ,foco :weight bold))))
   `(show-paren-match ((,class (:foreground ,foco :weight bold))))
   `(link ((,class (:foreground ,vinculo :underline t))))
   `(success ((,class (:foreground ,concluido))))
   `(warning ((,class (:foreground ,atencao))))
   `(error ((,class (:foreground ,prazo))))
   `(completions-common-part ((,class (:foreground ,foco))))
   `(completions-annotations ((,class (:foreground ,discreto))))
   `(font-lock-comment-face ((,class (:foreground ,discreto))))
   `(font-lock-string-face ((,class (:foreground ,concluido))))
   `(font-lock-keyword-face ((,class (:foreground ,rotulo))))
   `(font-lock-builtin-face ((,class (:foreground ,registro))))
   `(font-lock-constant-face ((,class (:foreground ,atencao))))
   `(font-lock-type-face ((,class (:foreground ,vinculo))))
   `(font-lock-function-name-face ((,class (:foreground ,texto :weight bold))))
   `(font-lock-variable-name-face ((,class (:foreground ,texto))))
   `(org-document-title ((,class (:foreground ,forte :weight bold))))
   `(org-document-info ((,class (:foreground ,rotulo))))
   `(org-document-info-keyword ((,class (:foreground ,discreto))))
   `(org-meta-line ((,class (:foreground ,discreto))))
   `(org-level-1 ((,class (:foreground ,forte :weight bold))))
   `(org-level-2 ((,class (:foreground ,texto :weight bold))))
   `(org-level-3 ((,class (:foreground ,texto :weight bold))))
   `(org-level-4 ((,class (:foreground ,texto :weight bold))))
   `(org-todo ((,class (:foreground ,atencao :weight bold))))
   `(org-done ((,class (:foreground ,concluido))))
   `(org-headline-done ((,class (:foreground ,discreto))))
   `(org-date ((,class (:foreground ,atencao))))
   `(org-special-keyword ((,class (:foreground ,discreto))))
   `(org-drawer ((,class (:foreground ,discreto))))
   `(org-tag ((,class (:foreground ,discreto :weight normal))))
   `(org-link ((,class (:foreground ,vinculo :underline t))))
   `(org-cite ((,class (:foreground ,citacao))))
   `(org-cite-key ((,class (:foreground ,citacao))))
   `(org-code ((,class (:foreground ,registro))))
   `(org-verbatim ((,class (:foreground ,registro))))
   `(org-block ((,class (:foreground ,rotulo :background ,tela))))
   `(org-table ((,class (:foreground ,texto))))
   `(org-checkbox ((,class (:foreground ,discreto))))
   `(org-ellipsis ((,class (:foreground ,discreto :underline nil))))
   `(org-agenda-structure ((,class (:foreground ,rotulo :weight bold))))
   `(org-agenda-date ((,class (:foreground ,texto))))
   `(org-agenda-date-today ((,class (:foreground ,foco :weight bold))))
   `(org-agenda-date-weekend ((,class (:foreground ,discreto))))
   `(org-scheduled ((,class (:foreground ,texto))))
   `(org-scheduled-today ((,class (:foreground ,texto))))
   `(org-scheduled-previously ((,class (:foreground ,prazo))))
   `(org-upcoming-deadline ((,class (:foreground ,atencao))))
   `(org-warning ((,class (:foreground ,prazo))))
   `(org-time-grid ((,class (:foreground ,tenue))))
   `(studium-deadline ((,class (:foreground ,discreto :slant italic))))
   `(studium-late ((,class (:foreground ,prazo :slant italic))))
   `(widget-field ((,class (:background ,campo))))))

(provide-theme 'studium)
;;; studium-theme.el ends here
)STUDIUM~")},
{"editors/emacs/studium.el", std::string_view(R"STUDIUM~(;;; studium.el --- Pesquisa acadêmica com o Studium  -*- lexical-binding: t; -*-

;; Version: 0.4.1
;; Package-Requires: ((emacs "27.1"))
;; Keywords: outlines, bib, calendar

;;; Commentary:

;; Reconhece os documentos de um projeto do Studium e liga, somente neles,
;; `studium-mode': agenda, busca, citações e registro de versões.
;; Fora de um projeto, nada muda no Emacs.
;;
;; Instalação: studium editor instala emacs
;; Nenhum arquivo seu é alterado.  Teclas: C-c s ? (veja `studium-prefix').

;;; Code:

(require 'json)
(require 'subr-x)
(require 'seq)

(defgroup studium nil
  "Pesquisa acadêmica com o Studium."
  :group 'applications
  :prefix "studium-")

(defcustom studium-program "studium"
  "Programa do Studium.  Aberto pelo painel, o Emacs usa a variável STUDIUM_BIN."
  :type 'string)

(defcustom studium-prefix "C-c s"
  "Prefixo das teclas do Studium, válido somente nos documentos de um projeto."
  :type 'string)

(defcustom studium-show-deadlines t
  "Se não for nil, mostra quanto falta ao lado de cada data em aberto."
  :type 'boolean)

(defcustom studium-use-theme t
  "Se não for nil, o Emacs aberto pelo painel usa o tema `studium'.
Um tema que você já tenha escolhido é sempre mantido."
  :type 'boolean)

(defvar-local studium-project nil "Identificador do projeto deste buffer.")
(defvar-local studium-root nil "Diretório do espaço de trabalho.")
(defvar-local studium--record nil "Dados do projeto, como devolvidos por `studium projeto mostra'.")

(defvar org-agenda-files)
(defvar org-cite-global-bibliography)
(defvar org-log-done)
(declare-function org-agenda-run-series "org-agenda" (name series))
(declare-function org-todo "org" (&optional arg))
(declare-function org-show-entry "org" ())
(declare-function term-char-mode "term" ())

;;;; Programa

(defun studium--binary ()
  "Caminho do programa."
  (let ((own (getenv "STUDIUM_BIN")))
    (if (and own (file-executable-p own)) own studium-program)))

(defun studium--call (&rest arguments)
  "Executa o studium com ARGUMENTS e devolve a saída.  Em erro, mostra o motivo."
  (unless (executable-find (studium--binary))
    (user-error "Studium: programa não encontrado; ajuste `studium-program'"))
  (let ((extra (and studium-project (list "-p" studium-project "--root" studium-root)))
        (coding-system-for-read 'utf-8)
        (coding-system-for-write 'utf-8))
    (with-temp-buffer
      (let ((status (apply #'call-process (studium--binary) nil t nil (append arguments extra)))
            (output (string-trim (buffer-string))))
        (unless (eq status 0) (user-error "%s" output))
        output))))

(defun studium--json (&rest arguments)
  "Executa o studium com ARGUMENTS e interpreta a resposta em JSON."
  (json-parse-string (apply #'studium--call (append arguments '("--json")))
                     :object-type 'alist :array-type 'list :null-object nil :false-object nil))

;;;; Projeto

(defun studium--locate (file)
  "Devolve (RAIZ . PROJETO) quando FILE pertence a um projeto."
  (when (and file (string-match "\\`\\(.*\\)/Proiecta/\\([a-z0-9-]+\\)/" file))
    (let ((root (match-string 1 file)) (id (match-string 2 file)))
      (and (file-exists-p (expand-file-name (concat "Proiecta/" id "/project.json") root))
           (cons root id)))))

(defun studium--require-project ()
  "Garante que o buffer atual conhece o seu projeto."
  (unless studium-project
    (let ((id (getenv "STUDIUM_PROJETO")) (root (getenv "STUDIUM_HOME")))
      (if (and id root (not (string-empty-p id)))
          (setq studium-project id studium-root root)
        (user-error "Este arquivo não pertence a um projeto do Studium")))))

(defun studium-directory ()
  "Diretório do projeto deste buffer."
  (studium--require-project)
  (expand-file-name (concat "Proiecta/" studium-project "/") studium-root))

(defun studium-record ()
  "Dados do projeto: título, entrega, dias restantes e entradas abertas."
  (when studium-project
    (or studium--record
        (setq studium--record (ignore-errors (studium--json "projeto" "mostra"))))))

(defun studium-mode-line ()
  "Projeto e prazo, para a linha de modo."
  (let ((days (alist-get 'days_left (studium-record))))
    (concat " " studium-project (and days (format " %d %s" days (if (= (abs days) 1) "dia" "dias"))))))

;;;; Navegação

(defun studium--open (item)
  "Abre ITEM, um destino de `studium indice'."
  (find-file (expand-file-name (alist-get 'file item) (studium-directory)))
  (let ((line (or (alist-get 'line item) 0)))
    (when (> line 0)
      (goto-char (point-min))
      (forward-line (1- line))
      (when (derived-mode-p 'org-mode) (org-show-entry)))))

;;;###autoload
(defun studium-go ()
  "Abre um documento ou uma entrada da agenda pelo nome."
  (interactive)
  (studium--require-project)
  (let* ((items (seq-filter (lambda (i) (not (string-empty-p (or (alist-get 'file i) "")))) (studium--json "indice")))
         (table (mapcar (lambda (i) (cons (alist-get 'label i) i)) items))
         (annotate (lambda (name)
                     (let ((i (cdr (assoc name table))))
                       (concat (propertize " " 'display '(space :align-to 60))
                               (propertize (format "%-9s %s" (alist-get 'kind i) (alist-get 'detail i)) 'face 'shadow)))))
         (choice (completing-read "Studium: "
                                  (lambda (string predicate action)
                                    (if (eq action 'metadata)
                                        `(metadata (annotation-function . ,annotate) (category . studium))
                                      (complete-with-action action table string predicate)))
                                  nil t)))
    (studium--open (cdr (assoc choice table)))))

;;;###autoload
(defun studium-panel ()
  "Abre o painel.  Se foi o painel que abriu o Emacs, grava tudo e volta para ele."
  (interactive)
  (if (not (string-empty-p (or (getenv "STUDIUM_PROJETO") "")))
      (save-buffers-kill-terminal)
    (let* ((name "studium") (project studium-project)
           (buffer (get-buffer (concat "*" name "*"))))
      (if (and buffer (get-buffer-process buffer))
          (pop-to-buffer-same-window buffer)
        (require 'term)
        (when buffer (kill-buffer buffer))
        (let ((new (apply #'make-term name (studium--binary) nil (and project (list "-p" project)))))
          (with-current-buffer new
            (term-char-mode)
            (set-process-sentinel (get-buffer-process new)
                                  (lambda (process _event)
                                    (when (memq (process-status process) '(exit signal))
                                      (kill-buffer (process-buffer process))))))
          (pop-to-buffer-same-window new))))))

;;;; Documentos

(defconst studium-templates '("nota" "fichamento" "hipotese" "experimento" "texto" "revisao" "reuniao" "progresso")
  "Modelos de documento.")

;;;###autoload
(defun studium-new-document (template title)
  "Cria um documento TITLE a partir de TEMPLATE e o abre."
  (interactive (progn (studium--require-project)
                      (list (completing-read "Modelo: " studium-templates nil t nil nil "nota")
                            (read-string "Título: "))))
  (let ((output (studium--call "nota" "nova" title "--modelo" template)))
    (when (string-match "Documento criado: \\(.*\\.org\\)" output)
      (find-file (expand-file-name (match-string 1 output) (studium-directory))))))

;;;###autoload
(defun studium-search (expression)
  "Procura EXPRESSION nos documentos do projeto."
  (interactive "sBuscar no projeto: ")
  (studium--require-project)
  (let ((matches (studium--json "busca" expression)) (directory (studium-directory)))
    (if (null matches) (message "Nenhuma ocorrência de \"%s\"" expression)
      (with-current-buffer (get-buffer-create "*Studium: busca*")
        (let ((inhibit-read-only t))
          (erase-buffer)
          (setq default-directory directory)
          (insert (format "Busca: %s\n\n" expression))
          (dolist (m matches)
            (insert (format "%s:%d:%s\n" (alist-get 'relative m) (alist-get 'line m) (alist-get 'excerpt m)))))
        (grep-mode)
        (goto-char (point-min))
        (pop-to-buffer (current-buffer))))))

;;;###autoload
(defun studium-record-version (description)
  "Grava os documentos do projeto e registra uma versão com DESCRIPTION."
  (interactive "sDescrição da versão: ")
  (let ((directory (studium-directory)))
    (save-some-buffers t (lambda () (and buffer-file-name (string-prefix-p directory (file-truename buffer-file-name)))))
    (message "%s" (studium--call "versao" "registra" description))))

;;;###autoload
(defun studium-quick-capture (text)
  "Registra TEXT como post-it Notae, sem sair do buffer corrente."
  (interactive "sCaptura Notae: ")
  (studium--require-project)
  (unless (string-empty-p (string-trim text))
    (message "%s" (studium--call "notae" "captura" text "--tipo" "post-it"))))

;;;; Agenda

;;;###autoload
(defun studium-schedule (entry)
  "Agenda ENTRY, escrita em uma linha: assunto, data e hora."
  (interactive "sAgendar (assunto 23/12 14h): ")
  (studium--require-project)
  (let ((answer (studium--call "agenda" "nova" entry)))
    (when-let ((buffer (find-buffer-visiting (expand-file-name "Agenda/agenda.org" (studium-directory)))))
      (with-current-buffer buffer (unless (buffer-modified-p) (revert-buffer t t t))))
    (message "%s" answer)))

(defun studium-org-files (&optional all)
  "Documentos Org do projeto atual ou, com ALL, de todos os projetos."
  (directory-files-recursively
   (if all (expand-file-name "Proiecta" studium-root) (studium-directory))
   "\\`[^.#].*\\.org\\'" nil
   (lambda (directory) (not (string-prefix-p "." (file-name-nondirectory directory))))))

;;;###autoload
(defun studium-agenda (all)
  "Mostra a agenda do Org para o projeto.  Com prefixo ALL, para todos os projetos."
  (interactive "P")
  (studium--require-project)
  (require 'org-agenda)
  (org-agenda-run-series
   (if all "Studium" (format "Studium: %s" studium-project))
   `(((agenda "" ((org-agenda-span 14) (org-agenda-start-day "today") (org-deadline-warning-days 30)))
      (todo "TODO" ((org-agenda-overriding-header "Em aberto"))))
     ((org-agenda-files ',(studium-org-files all))))))

(defun studium-toggle-done ()
  "Conclui ou reabre o título atual, com a data de conclusão."
  (interactive)
  (let ((org-log-done 'time)) (org-todo (if (member (org-get-todo-state) '("DONE")) "TODO" "DONE")))
  (studium-refresh-deadlines))
(declare-function org-get-todo-state "org" ())

(defconst studium--date-regexp "<\\([0-9]\\{4\\}-[0-9][0-9]-[0-9][0-9]\\)[^>\n]*>")

(defun studium-insert-date (text)
  "Escreve a data descrita em TEXT, ou troca a que está na linha.
Aceita 30/06, sexta, +10d."
  (interactive "sData (30/06, sexta, +10d): ")
  (let ((stamp (studium--call "__data" text)))
    (save-excursion
      (beginning-of-line)
      (if (re-search-forward studium--date-regexp (line-end-position) t)
          (replace-match stamp t t)
        (setq text nil)))
    (unless text (insert stamp)))
  (studium-refresh-deadlines))

;;;; Prazos ao lado das datas

(defface studium-deadline '((t :inherit shadow :slant italic)) "Quanto falta para uma data.")
(defface studium-late '((t :inherit warning :slant italic)) "Data vencida.")

(defun studium--today ()
  "Dia atual, como número absoluto."
  (time-to-days (let ((fixed (getenv "STUDIUM_AGORA")))
                  (if (and fixed (>= (length fixed) 10)) (date-to-time (concat (substring fixed 0 10) "T12:00:00")) (current-time)))))

(defun studium-refresh-deadlines ()
  "Atualiza a indicação de quanto falta ao lado de cada data em aberto."
  (when (derived-mode-p 'org-mode)
    (remove-overlays (point-min) (point-max) 'studium t)
    (when studium-show-deadlines
      (save-excursion
        (save-match-data
          (goto-char (point-min))
          (let ((today (studium--today)) (open t))
            (while (re-search-forward (concat "^\\(\\*+\\) \\(DONE\\)?\\|" studium--date-regexp) nil t)
              (if (match-beginning 1)
                  (setq open (not (match-beginning 2)))
                (when open
                  (let* ((days (- (time-to-days (date-to-time (concat (match-string 3) "T12:00:00"))) today))
                         (text (cond ((= days 0) "hoje") ((= days 1) "amanhã")
                                     ((> days 0) (format "em %d dias" days))
                                     (t (format "há %d %s" (- days) (if (= days -1) "dia" "dias")))))
                         (overlay (make-overlay (line-beginning-position) (line-end-position))))
                    (overlay-put overlay 'studium t)
                    (overlay-put overlay 'evaporate t)
                    (overlay-put overlay 'after-string
                                 (propertize (concat "  " text) 'face (if (< days 0) 'studium-late 'studium-deadline)))))))))))))

;;;; Biblioteca de redação

(defun studium-insert-material ()
  "Seleciona uma biblioteca e insere a referência no ponto atual, sem gravar o buffer."
  (interactive)
  (unless studium-project (user-error "Arquivo fora de um projeto do Studium"))
  (let* ((type (completing-read "Biblioteca: " '("Citações" "Figuras" "Tabelas" "Fórmulas" "Código" "Textos") nil t))
         (items (studium--json "scriptorium" "biblioteca" "--tipo" type))
         (choices (mapcar (lambda (item)
                            (cons (format "%s — %s" (alist-get 'id item) (alist-get 'titulo item)) item)) items)))
    (unless choices (user-error "Nenhum material nesta biblioteca"))
    (let ((item (cdr (assoc (completing-read "Inserir: " choices nil t) choices))))
      (atomic-change-group (insert (alist-get 'insercao item))))))

;;;; Modo

(defvar studium-command-map
  (let ((map (make-sparse-keymap)))
    (define-key map "i" #'studium-go)
    (define-key map "l" #'studium-insert-material)
    (define-key map "n" #'studium-new-document)
    (define-key map "c" #'studium-quick-capture)
    (define-key map "a" #'studium-schedule)
    (define-key map "A" #'studium-agenda)
    (define-key map "b" #'studium-search)
    (define-key map "v" #'studium-record-version)
    (define-key map "t" #'studium-toggle-done)
    (define-key map "d" #'studium-insert-date)
    (define-key map "s" #'studium-panel)
    map)
  "Comandos do Studium, depois de `studium-prefix'.")

(defvar studium-mode-map (make-sparse-keymap) "Teclas de `studium-mode'.")

(defun studium--after-save ()
  "Atualiza prazos e linha de modo depois de gravar."
  (setq studium--record nil)
  (studium-refresh-deadlines))

;;;###autoload
(define-minor-mode studium-mode
  "Agenda, busca, citações e versões do Studium neste documento."
  :lighter (:eval (studium-mode-line))
  :keymap studium-mode-map
  (if (not studium-mode)
      (progn (remove-hook 'after-save-hook #'studium--after-save t)
             (remove-overlays (point-min) (point-max) 'studium t))
    (define-key studium-mode-map (kbd studium-prefix) studium-command-map)
    (add-hook 'after-save-hook #'studium--after-save nil t)
    (when (derived-mode-p 'org-mode)
      (setq-local org-log-done 'time)
      (setq-local org-cite-global-bibliography
                  (list (expand-file-name "Bibliotheca/referencias.bib" (studium-directory))))
      (add-hook 'completion-at-point-functions #'studium-complete-citation nil t)
      (studium-refresh-deadlines))))

(defun studium-complete-citation ()
  "Completa as chaves do BibTeX depois de [cite:@."
  (let ((end (point)) (start (save-excursion (skip-chars-backward "A-Za-z0-9_:.-") (point))))
    (when (and (eq (char-before start) ?@) (save-excursion (re-search-backward "\\[cite[^]\n]*\\=" (line-beginning-position) t)))
      (let ((references (studium--json "referencias")))
        (list start end (mapcar (lambda (r) (alist-get 'key r)) references)
              :exclusive 'no
              :annotation-function
              (lambda (key)
                (let ((r (seq-find (lambda (r) (equal key (alist-get 'key r))) references)))
                  (format "  %s  %s" (alist-get 'year r) (truncate-string-to-width (or (alist-get 'title r) "") 60)))))))))

;;;###autoload
(defun studium-maybe-enable ()
  "Liga `studium-mode' quando o arquivo pertence a um projeto."
  (when-let ((found (and buffer-file-name
                         (string-match-p "\\.\\(org\\|bib\\|md\\|txt\\)\\'" buffer-file-name)
                         (studium--locate (file-truename buffer-file-name)))))
    (setq studium-root (car found) studium-project (cdr found))
    (studium-mode 1)))

;;;###autoload
(define-minor-mode global-studium-mode
  "Reconhece automaticamente os documentos dos projetos do Studium."
  :global t
  (if global-studium-mode
      (progn (add-hook 'find-file-hook #'studium-maybe-enable)
             (dolist (buffer (buffer-list)) (with-current-buffer buffer (studium-maybe-enable))))
    (remove-hook 'find-file-hook #'studium-maybe-enable)))

(defun studium--start ()
  "Prepara o Emacs aberto pelo painel."
  (when (and studium-use-theme (null custom-enabled-themes)
             (not (string-empty-p (or (getenv "STUDIUM_PROJETO") ""))))
    (load-theme 'studium t)))

(add-to-list 'custom-theme-load-path (file-name-directory (or load-file-name buffer-file-name default-directory)))
(global-studium-mode 1)
(if after-init-time (studium--start) (add-hook 'after-init-hook #'studium--start))

(provide 'studium)
;;; studium.el ends here
)STUDIUM~")},
{"editors/nvim/lua/studium/health.lua", std::string_view(R"STUDIUM~(-- :checkhealth studium
local M = {}

function M.check()
  local h = vim.health
  local start, ok, warn, erro = h.start or h.report_start, h.ok or h.report_ok, h.warn or h.report_warn, h.error or h.report_error
  start('studium')
  local programa = vim.env.STUDIUM_BIN or vim.g.studium_programa or 'studium'
  if vim.fn.executable(programa) == 0 then
    erro('programa não encontrado: ' .. programa, { 'Instale com install.sh e confira se ~/.local/bin está no PATH.' })
    return
  end
  ok(vim.trim(vim.fn.system({ programa, '--version' })) .. ' em ' .. vim.fn.exepath(programa))
  if vim.b.studium_projeto then
    ok('projeto deste arquivo: ' .. vim.b.studium_projeto)
  else
    warn('o arquivo atual não pertence a um projeto do Studium; os comandos ficam inativos nele')
  end
end

return M
)STUDIUM~")},
{"editors/nvim/lua/studium/init.lua", std::string_view(R"STUDIUM~(-- Studium para Neovim. A base é a mesma do Vim (autoload/studium.vim); aqui fica o que só o Neovim oferece.
local M = {}

-- Usa vim.ui.select: se você tem Telescope, fzf-lua ou outro seletor, é ele que aparece.
function M.escolher(destinos)
  vim.ui.select(destinos, {
    prompt = 'Studium',
    format_item = function(d) return string.format('%-9s  %s  %s', d.kind, d.label, d.detail) end,
  }, function(d)
    if d then vim.fn['studium#abre'](d) end
  end)
end

-- Opcional, para quem prefere configurar em Lua: require('studium').setup { mapas = false }
function M.setup(opcoes)
  for nome, valor in pairs(opcoes or {}) do
    if nome == 'programa' then
      vim.g.studium_programa = valor
    else
      vim.g['studium_sem_' .. nome] = valor and 0 or 1
    end
  end
end

return M
)STUDIUM~")},
{"editors/vim/after/syntax/org.vim", std::string_view(R"STUDIUM~(" Sintaxe do Org para quem não tem outra. Se um plugin de Org já coloriu o arquivo, este não faz nada.
if exists('b:current_syntax') | finish | endif
syntax spell toplevel

syntax match orgPalavraChave /^\s*#+\S\+:\?.*$/ contains=orgTitulo
syntax match orgTitulo /\c^#+TITLE:\s*\zs.*$/ contained
syntax match orgComentario /^\s*#\%( .*\)\?$/
syntax match orgNivel1 /^\* .*$/ contains=orgAberta,orgConcluida,orgEtiqueta,orgData,orgCitacao,orgLink,@Spell
syntax match orgNivel2 /^\*\* .*$/ contains=orgAberta,orgConcluida,orgEtiqueta,orgData,orgCitacao,orgLink,@Spell
syntax match orgNivel3 /^\*\{3,} .*$/ contains=orgAberta,orgConcluida,orgEtiqueta,orgData,orgCitacao,orgLink,@Spell
syntax match orgAberta /\%(^\*\+ \)\@<=TODO\>/ contained
syntax match orgConcluida /\%(^\*\+ \)\@<=DONE\>/ contained
syntax match orgEtiqueta /\s\zs:[[:alnum:]_@:]\+:\s*$/ contained
syntax match orgPrazo /\<\%(DEADLINE\|SCHEDULED\|CLOSED\):/
syntax match orgData /<\d\{4}-\d\d-\d\d[^>]*>/
syntax match orgDataInativa /\[\d\{4}-\d\d-\d\d[^\]]*\]/
syntax region orgGaveta start=/^\s*:[A-Z][[:alnum:]_-]*:\s*$/ end=/^\s*:END:\s*$/ keepend
syntax region orgBloco start=/\c^\s*#+begin_\z(\S\+\).*$/ end=/\c^\s*#+end_\z1\s*$/ keepend
syntax match orgMarcador /^\s*\zs\%([-+]\|\d\+[.)]\)\ze /
syntax match orgCaixa /\%(^\s*\%([-+]\|\d\+[.)]\) \)\@<=\[[ xX-]\]/
syntax match orgTabela /^\s*|.*$/ contains=orgCitacao,orgLink
syntax match orgCitacao /\[cite\%(\/[^:\]]*\)\?:[^\]]*\]/
syntax match orgLink /\[\[[^\]]*\]\%(\[[^\]]*\]\)\?\]/
syntax match orgNegrito /\%(^\|[[:space:]('"{]\)\@<=\*[^ *]\%([^*]*[^ *]\)\?\*\%($\|[[:space:])'"}.,;:!?-]\)\@=/ contains=@Spell
syntax match orgItalico /\%(^\|[[:space:]('"{]\)\@<=\/[^ \/]\%([^\/]*[^ \/]\)\?\/\%($\|[[:space:])'"}.,;:!?-]\)\@=/ contains=@Spell
syntax match orgCodigo /\%(^\|[[:space:]('"{]\)\@<=\([=~]\)[^ =~]\%([^=~]*[^ =~]\)\?\1\%($\|[[:space:])'"}.,;:!?-]\)\@=/

highlight default link orgPalavraChave Comment
highlight default link orgTitulo Title
highlight default link orgComentario Comment
highlight default link orgNivel1 Title
highlight default link orgNivel2 Title
highlight default link orgNivel3 Title
highlight default link orgAberta Todo
highlight default link orgConcluida String
highlight default link orgEtiqueta Comment
highlight default link orgPrazo Comment
highlight default link orgData Constant
highlight default link orgDataInativa Comment
highlight default link orgGaveta Comment
highlight default link orgBloco Special
highlight default link orgMarcador Delimiter
highlight default link orgCaixa Delimiter
highlight default link orgTabela Normal
highlight default link orgCitacao Identifier
highlight default link orgLink Underlined
highlight default link orgCodigo Special
highlight default orgNegrito term=bold cterm=bold gui=bold
highlight default orgItalico term=italic cterm=italic gui=italic

let b:current_syntax = 'org'
)STUDIUM~")},
{"editors/vim/autoload/studium.vim", std::string_view(R"STUDIUM~(" Studium para Vim e Neovim. Tudo que depende de dados passa pelo programa studium:
" datas, busca, agenda e referências têm um só comportamento, no painel, no shell e no editor.

let s:nvim = has('nvim')
let s:avisos = s:nvim || has('patch-9.0.0067')

function! s:programa() abort
  if !empty($STUDIUM_BIN) && executable($STUDIUM_BIN) | return $STUDIUM_BIN | endif
  return get(g:, 'studium_programa', 'studium')
endfunction

function! s:diz(texto) abort
  redraw
  echomsg 'studium: ' . a:texto
endfunction

function! s:erro(texto) abort
  redraw
  echohl ErrorMsg
  echomsg a:texto =~# '^studium:' ? a:texto : 'studium: ' . a:texto
  echohl None
endfunction

" Executa o studium e devolve a saída. Em erro, mostra o motivo e devolve v:null.
function! studium#executa(...) abort
  if !executable(s:programa())
    call s:erro('programa não encontrado. Defina g:studium_programa ou ajuste o PATH.')
    return v:null
  endif
  let l:args = copy(a:000)
  if exists('b:studium_projeto') | call extend(l:args, ['-p', b:studium_projeto, '--root', b:studium_raiz]) | endif
  let l:saida = system(join(map([s:programa()] + l:args, 'shellescape(v:val)'), ' '))
  if v:shell_error
    call s:erro(trim(l:saida))
    return v:null
  endif
  return l:saida
endfunction

function! s:json(...) abort
  let l:saida = call('studium#executa', a:000 + ['--json'])
  return l:saida is v:null ? [] : json_decode(l:saida)
endfunction

function! s:pasta() abort
  return b:studium_raiz . '/Proiecta/' . b:studium_projeto
endfunction

function! s:exige_projeto() abort
  if exists('b:studium_projeto') | return 1 | endif
  if !empty($STUDIUM_PROJETO) && !empty($STUDIUM_HOME)
    let b:studium_projeto = $STUDIUM_PROJETO
    let b:studium_raiz = $STUDIUM_HOME
    return 1
  endif
  call s:erro('este arquivo não pertence a um projeto do Studium.')
  return 0
endfunction

" ---------------------------------------------------------------- ativação

" Reconhece os arquivos de um projeto. Fora dele, nada muda no editor.
function! studium#ativar() abort
  let l:partes = matchlist(expand('%:p'), '^\(.*\)/Proiecta/\([a-z0-9-]\+\)/')
  if empty(l:partes) || !filereadable(l:partes[1] . '/Proiecta/' . l:partes[2] . '/project.json') | return | endif
  let b:studium_raiz = l:partes[1]
  let b:studium_projeto = l:partes[2]

  if &filetype ==# 'org' || expand('%:e') ==# 'org'
    setlocal omnifunc=studium#completa_citacao
    setlocal linebreak wrap
    if exists('+breakindent') | setlocal breakindent | endif
    setlocal foldmethod=expr foldexpr=studium#dobra(v:lnum) foldlevel=99
    setlocal comments=fb:-,fb:+,b:#\  commentstring=#\ %s
    if !get(g:, 'studium_sem_ortografia', 0) && !empty(globpath(&runtimepath, 'spell/pt.utf-8.spl'))
      setlocal spell spelllang=pt,en
    endif
    call studium#prazos()
  endif

  if !get(g:, 'studium_sem_mapas', 0)
    nnoremap <silent><buffer> <LocalLeader>si :StudiumIr<CR>
    nnoremap <silent><buffer> <LocalLeader>sl :StudiumBiblioteca<CR>
    nnoremap <buffer> <LocalLeader>sn :StudiumNota<Space>
    nnoremap <buffer> <LocalLeader>sc :StudiumCaptura<Space>
    nnoremap <buffer> <LocalLeader>sa :StudiumAgenda<Space>
    nnoremap <buffer> <LocalLeader>sb :StudiumBusca<Space>
    nnoremap <buffer> <LocalLeader>sv :StudiumVersao<Space>
    nnoremap <silent><buffer> <LocalLeader>st :StudiumConclui<CR>
    nnoremap <silent><buffer> <LocalLeader>sd :StudiumData<CR>
    nnoremap <silent><buffer> <LocalLeader>s+ :<C-U>call studium#desloca(v:count1)<CR>
    nnoremap <silent><buffer> <LocalLeader>s- :<C-U>call studium#desloca(-v:count1)<CR>
    nnoremap <silent><buffer> <LocalLeader>ss :Studium<CR>
  endif
  " A linha de estado do Studium só aparece para quem não escolheu outra.
  if empty(&g:statusline) && !get(g:, 'studium_sem_estado', 0)
    setlocal statusline=%!studium#estado()
    if &laststatus < 2 | set laststatus=2 | endif
  endif
endfunction

" Aberto pelo Studium e sem tema escolhido: usa as cores do Studium.
function! studium#inicio() abort
  if empty($STUDIUM_PROJETO) || get(g:, 'studium_sem_tema', 0) || exists('g:colors_name') | return | endif
  if has('termguicolors') && ($COLORTERM ==# 'truecolor' || $COLORTERM ==# '24bit') | set termguicolors | endif
  silent! syntax enable
  silent! colorscheme studium
endfunction

function! studium#gravado() abort
  if !exists('b:studium_projeto') | return | endif
  unlet! b:studium_ficha
  let s:referencias = {}
  call studium#prazos()
endfunction

" ---------------------------------------------------------------- estado

function! studium#ficha() abort
  if !exists('b:studium_projeto') | return {} | endif
  if !exists('b:studium_ficha')
    let l:dados = s:json('projeto', 'mostra')
    let b:studium_ficha = type(l:dados) == type({}) ? l:dados : {}
  endif
  return b:studium_ficha
endfunction

" Projeto, prazo, arquivo e posição, na ordem do painel.
function! studium#estado() abort
  let l:buffer = winbufnr(get(g:, 'statusline_winid', win_getid()))
  let l:projeto = getbufvar(l:buffer, 'studium_projeto', '')
  let l:ficha = getbufvar(l:buffer, 'studium_ficha', {})
  if empty(l:ficha) && l:buffer == bufnr('%') | let l:ficha = studium#ficha() | endif
  let l:prazo = has_key(l:ficha, 'days_left') ? '   ' . l:ficha.days_left . (abs(l:ficha.days_left) == 1 ? ' dia' : ' dias') : ''
  return ' ' . l:projeto . l:prazo . '   %t%( %m%r%)%=%l/%L  %p %% '
endfunction

" ---------------------------------------------------------------- navegação

function! s:destinos() abort
  return filter(s:json('indice'), 'has_key(v:val, "file") && !empty(v:val.file)')
endfunction

function! s:abre(destino) abort
  execute 'edit' fnameescape(s:pasta() . '/' . a:destino.file)
  if get(a:destino, 'line', 0) > 0
    call cursor(a:destino.line, 1)
    normal! zv
  endif
endfunction

function! studium#ir(texto) abort
  if !s:exige_projeto() | return | endif
  let l:destinos = s:destinos()
  if empty(l:destinos) | return | endif
  if !empty(a:texto)
    let l:exatos = filter(copy(l:destinos), 'v:val.label ==? a:texto')
    if empty(l:exatos)
      let l:exatos = exists('*matchfuzzy') ? matchfuzzy(l:destinos, a:texto, {'key': 'label'}) : filter(copy(l:destinos), 'v:val.label =~? "\\V" . escape(a:texto, "\\")')
    endif
    if empty(l:exatos) | call s:erro('nada encontrado para "' . a:texto . '".') | return | endif
    call s:abre(l:exatos[0])
    return
  endif
  if s:nvim
    call luaeval('require("studium").escolher(_A)', l:destinos)
    return
  endif
  let l:linhas = map(copy(l:destinos), {i, d -> printf('%3d  %-9s %s', i + 1, d.kind, d.label)})
  let l:n = inputlist(['Abrir (número e Enter):'] + l:linhas)
  if l:n > 0 && l:n <= len(l:destinos) | call s:abre(l:destinos[l:n - 1]) | endif
endfunction

function! studium#abre(destino) abort
  call s:abre(a:destino)
endfunction

function! studium#completa_ir(inicio, linha, posicao) abort
  if !s:exige_projeto() | return [] | endif
  return filter(map(s:destinos(), 'v:val.label'), 'v:val =~? "\\V" . escape(a:inicio, "\\")')
endfunction

function! studium#painel() abort
  if !empty($STUDIUM_PROJETO)  " foi o painel que abriu este editor
    confirm wqall
    return
  endif
  let l:cmd = shellescape(s:programa()) . (exists('b:studium_projeto') ? ' -p ' . shellescape(b:studium_projeto) : '')
  if s:nvim
    tabnew
    call termopen(l:cmd, {'on_exit': {-> execute('silent! bdelete!')}})
    startinsert
  elseif has('terminal')
    execute 'tab terminal ++close' l:cmd
  else
    execute '!' . l:cmd
  endif
  checktime
endfunction

" ---------------------------------------------------------------- documentos

let s:modelos = ['nota', 'fichamento', 'hipotese', 'experimento', 'texto', 'revisao', 'reuniao', 'progresso']

function! studium#nota(texto) abort
  if !s:exige_projeto() | return | endif
  let l:palavras = split(a:texto)
  let l:modelo = !empty(l:palavras) && index(s:modelos, l:palavras[0]) >= 0 ? remove(l:palavras, 0) : 'nota'
  let l:titulo = join(l:palavras)
  if empty(l:titulo) | let l:titulo = input('Título (' . l:modelo . '): ') | endif
  if empty(l:titulo) | return | endif
  let l:saida = studium#executa('nota', 'nova', l:titulo, '--modelo', l:modelo)
  if l:saida is v:null | return | endif
  let l:arquivo = matchstr(l:saida, 'Documento criado: \zs.*\.org')
  call s:abre({'file': l:arquivo})
endfunction

function! studium#completa_nota(inicio, linha, posicao) abort
  return len(split(a:linha[:a:posicao], '\s\+', 1)) > 2 ? [] : filter(copy(s:modelos), 'v:val =~# "^" . a:inicio')
endfunction

function! studium#busca(expressao) abort
  if !s:exige_projeto() | return | endif
  let l:itens = map(s:json('busca', a:expressao), {_, m -> {'filename': s:pasta() . '/' . m.relative, 'lnum': m.line, 'text': m.excerpt}})
  if empty(l:itens) | call s:diz('nenhuma ocorrência de "' . a:expressao . '".') | return | endif
  call setqflist([], ' ', {'title': 'Studium: ' . a:expressao, 'items': l:itens})
  copen
endfunction

function! studium#versao(descricao) abort
  if !s:exige_projeto() | return | endif
  silent wall
  let l:saida = studium#executa('versao', 'registra', a:descricao)
  if l:saida isnot v:null | call s:diz(trim(l:saida)) | endif
endfunction

" ---------------------------------------------------------------- agenda

function! studium#agenda(texto) abort
  if !s:exige_projeto() | return | endif
  if empty(a:texto) | call s:abre({'file': 'Agenda/agenda.org'}) | return | endif
  let l:saida = studium#executa('agenda', 'nova', a:texto)
  if l:saida isnot v:null
    checktime
    call s:diz(trim(l:saida))
  endif
endfunction

" TODO <-> DONE, com a data de conclusão, no formato do Org.
function! studium#conclui() abort
  let l:linha = search('^\*\+ ', 'bcnW')
  if !l:linha | call s:erro('nenhum título acima do cursor.') | return | endif
  let l:texto = getline(l:linha)
  let l:abaixo = getline(l:linha + 1)
  let l:plano = l:abaixo =~# '^\s*\%(DEADLINE\|SCHEDULED\|CLOSED\):'
  if l:texto =~# '^\*\+ TODO\>'
    call setline(l:linha, substitute(l:texto, '\<TODO\>', 'DONE', ''))
    let l:carimbo = 'CLOSED: [' . s:carimbo(strftime('%Y-%m-%d')) . strftime(' %H:%M') . ']'
    if l:plano | call setline(l:linha + 1, substitute(l:abaixo, '^\s*', '&' . l:carimbo . ' ', ''))
    else | call append(l:linha, l:carimbo) | endif
  elseif l:texto =~# '^\*\+ DONE\>'
    call setline(l:linha, substitute(l:texto, '\<DONE\>', 'TODO', ''))
    if l:plano
      let l:resto = substitute(l:abaixo, 'CLOSED: \[[^]]*\]\s*', '', '')
      if l:resto =~# '^\s*$' | silent execute (l:linha + 1) . 'delete _' | else | call setline(l:linha + 1, l:resto) | endif
    endif
  else
    call setline(l:linha, substitute(l:texto, '^\*\+ ', '&TODO ', ''))
  endif
  call studium#prazos()
endfunction

function! s:carimbo(iso) abort
  return a:iso . ' ' . ['dom', 'seg', 'ter', 'qua', 'qui', 'sex', 'sáb'][strftime('%w', strptime('%Y-%m-%d', a:iso)) % 7]
endfunction

let s:data = '<\d\{4}-\d\d-\d\d[^>]*>'

" Escreve uma data, ou troca a que está na linha. Aceita 30/06, sexta, +10d.
function! studium#data(texto) abort
  let l:texto = empty(a:texto) ? input('Data (30/06, sexta, +10d): ') : a:texto
  if empty(l:texto) | return | endif
  let l:nova = studium#executa('__data', l:texto)
  if l:nova is v:null | return | endif
  let l:nova = trim(l:nova)
  let l:linha = getline('.')
  if l:linha =~# s:data
    call setline('.', substitute(l:linha, s:data, l:nova, ''))
  else
    let l:coluna = col('.')
    call setline('.', strpart(l:linha, 0, l:coluna) . (l:linha =~# '\S$' && l:coluna >= strlen(l:linha) ? ' ' : '') . l:nova . strpart(l:linha, l:coluna))
  endif
  call studium#prazos()
endfunction

" Avança ou recua, em dias, a data da linha.
function! studium#desloca(dias) abort
  let l:linha = getline('.')
  let l:atual = matchstr(l:linha, s:data)
  if empty(l:atual) | call s:erro('nenhuma data nesta linha.') | return | endif
  let l:base = matchstr(l:atual, '\d\{4}-\d\d-\d\d')
  let l:nova = studium#executa('__data', printf('%+dd', a:dias), l:base)
  if l:nova is v:null | return | endif
  let l:resto = matchstr(l:atual, '^<\S\+\%( [^0-9 +>.-]\+\)\?\zs.*\ze>$')
  call setline('.', substitute(l:linha, s:data, trim(l:nova)[:-2] . l:resto . '>', ''))
  call studium#prazos()
endfunction

" Ao lado de cada prazo em aberto, quanto falta.
function! studium#prazos() abort
  if !s:avisos || !exists('b:studium_projeto') || !exists('*strptime') || get(g:, 'studium_sem_avisos', 0) | return | endif
  if s:nvim
    if !exists('s:espaco') | let s:espaco = nvim_create_namespace('studium') | endif
    call nvim_buf_clear_namespace(0, s:espaco, 0, -1)
  else
    if empty(prop_type_get('studium_prazo')) | call prop_type_add('studium_prazo', {'highlight': 'StudiumPrazo'}) | endif
    if empty(prop_type_get('studium_atraso')) | call prop_type_add('studium_atraso', {'highlight': 'StudiumAtraso'}) | endif
    call prop_remove({'types': ['studium_prazo', 'studium_atraso'], 'all': 1})
  endif
  let l:hoje = strptime('%Y-%m-%d', empty($STUDIUM_AGORA) ? strftime('%Y-%m-%d') : $STUDIUM_AGORA[:9])
  let l:aberta = 1
  for l:n in range(1, min([line('$'), 5000]))
    let l:linha = getline(l:n)
    if l:linha =~# '^\*\+ ' | let l:aberta = l:linha !~# '^\*\+ DONE\>' | endif
    if !l:aberta || l:linha !~# '<\d\{4}-\d\d-\d\d' | continue | endif
    let l:data = strptime('%Y-%m-%d', matchstr(l:linha, '<\zs\d\{4}-\d\d-\d\d'))
    let l:dias = float2nr(round((l:data - l:hoje) / 86400.0))
    let l:texto = l:dias == 0 ? 'hoje' : l:dias == 1 ? 'amanhã' : l:dias > 0 ? 'em ' . l:dias . ' dias' : 'há ' . -l:dias . (l:dias == -1 ? ' dia' : ' dias')
    let l:grupo = l:dias < 0 ? 'atraso' : 'prazo'
    if s:nvim
      call nvim_buf_set_extmark(0, s:espaco, l:n - 1, 0, {'virt_text': [['  ' . l:texto, l:grupo ==# 'atraso' ? 'StudiumAtraso' : 'StudiumPrazo']], 'virt_text_pos': 'eol'})
    else
      call prop_add(l:n, 0, {'type': 'studium_' . l:grupo, 'text': '  ' . l:texto, 'text_align': 'after'})
    endif
  endfor
endfunction

" ---------------------------------------------------------------- texto

function! studium#dobra(linha) abort
  let l:nivel = strlen(matchstr(getline(a:linha), '^\*\+\ze '))
  return l:nivel ? '>' . l:nivel : '='
endfunction

let s:referencias = {}

" Ctrl-X Ctrl-O depois de [cite:@ : chaves de Bibliotheca/referencias.bib.
function! studium#completa_citacao(procura, base) abort
  if a:procura
    let l:antes = strpart(getline('.'), 0, col('.') - 1)
    let l:arroba = strridx(l:antes, '@')
    return l:arroba >= 0 && strpart(l:antes, l:arroba) =~# '^@[A-Za-z0-9_:.-]*$' ? l:arroba + 1 : -3
  endif
  if !exists('b:studium_projeto') | return [] | endif
  if !has_key(s:referencias, b:studium_projeto) | let s:referencias[b:studium_projeto] = s:json('referencias') | endif
  let l:padrao = '\V' . escape(a:base, '\')
  let l:achadas = filter(copy(s:referencias[b:studium_projeto]), {_, r -> empty(a:base) || r.key =~? l:padrao || r.title =~? l:padrao || r.author =~? l:padrao})
  return map(l:achadas, {_, r -> {'word': r.key, 'menu': r.year . '  ' . strcharpart(r.title, 0, 60), 'info': r.author . "\n" . r.title}})
endfunction

highlight default link StudiumPrazo Comment
highlight default link StudiumAtraso WarningMsg


" Captura rápida sem mudar a janela ou o buffer de origem.
function! studium#captura(texto) abort
  if !s:exige_projeto() | return | endif
  let l:texto = empty(a:texto) ? input('Captura Notae: ') : a:texto
  if empty(trim(l:texto)) | return | endif
  let l:saida = studium#executa('notae', 'captura', l:texto, '--tipo', 'post-it')
  if l:saida isnot v:null | call s:diz(trim(l:saida)) | endif
endfunction

" Insere no buffer atual, e não no arquivo em disco; permite desfazer normalmente.
function! studium#biblioteca() abort
  if !s:exige_projeto() | return | endif
  let l:categorias = ['Citações', 'Figuras', 'Tabelas', 'Fórmulas', 'Código', 'Textos']
  let l:n = inputlist(['Biblioteca:'] + map(copy(l:categorias), {i, v -> printf('%d  %s', i + 1, v)}))
  if l:n < 1 || l:n > len(l:categorias) | return | endif
  let l:itens = s:json('scriptorium', 'biblioteca', '--tipo', l:categorias[l:n-1])
  if empty(l:itens) | call s:erro('Nenhum material nesta biblioteca.') | return | endif
  let l:n = inputlist(['Inserir:'] + map(copy(l:itens), {i, v -> printf('%d  %s  %s', i+1, v.id, v.titulo)}))
  if l:n < 1 || l:n > len(l:itens) | return | endif
  let l:linha = getline('.')
  let l:pos = col('.') - 1
  let l:partes = split(strpart(l:linha, 0, l:pos) . l:itens[l:n-1].insercao . strpart(l:linha, l:pos), "\n", 1)
  call setline('.', l:partes[0])
  if len(l:partes)>1
    undojoin
    call append(line('.'), l:partes[1:])
  endif
endfunction
)STUDIUM~")},
{"editors/vim/colors/studium.vim", std::string_view(R"STUDIUM~(" Tema Studium: as mesmas cores e os mesmos significados do painel (docs/DESIGN.md, seção 3).
" Os valores vêm de src/ui/theme.cpp; o teste "tokens" acusa qualquer diferença.
highlight clear
if exists('syntax_on') | syntax reset | endif
set background=dark
let g:colors_name = 'studium'

let s:tinta = {
      \ 'tela':      ['#1d2021', 234], 'faixa':     ['#282828', 235], 'campo':     ['#32302f', 236],
      \ 'selecao':   ['#3c3836', 237], 'fio':       ['#504945', 239], 'tenue':     ['#665c54', 241],
      \ 'discreto':  ['#928374', 245], 'rotulo':    ['#a89984', 246], 'texto':     ['#ebdbb2', 223],
      \ 'forte':     ['#fbf1c7', 229], 'foco':      ['#fabd2f', 214], 'vinculo':   ['#83a598', 109],
      \ 'registro':  ['#8ec07c', 108], 'concluido': ['#b8bb26', 142], 'atencao':   ['#fe8019', 208],
      \ 'prazo':     ['#fb4934', 167], 'citacao':   ['#d3869b', 175] }

function! s:h(grupo, frente, ...) abort
  let l:fundo = get(a:, 1, '')
  let l:estilo = get(a:, 2, 'NONE')
  let l:f = empty(a:frente) ? ['NONE', 'NONE'] : s:tinta[a:frente]
  let l:b = empty(l:fundo) ? ['NONE', 'NONE'] : s:tinta[l:fundo]
  execute 'highlight' a:grupo 'guifg=' . l:f[0] 'ctermfg=' . l:f[1] 'guibg=' . l:b[0] 'ctermbg=' . l:b[1] 'gui=' . l:estilo 'cterm=' . l:estilo
endfunction

call s:h('Normal', 'texto', 'tela')
call s:h('Cursor', 'tela', 'foco')
call s:h('CursorLine', '', 'faixa')
call s:h('CursorColumn', '', 'faixa')
call s:h('ColorColumn', '', 'faixa')
call s:h('CursorLineNr', 'foco', 'faixa')
call s:h('LineNr', 'tenue')
call s:h('SignColumn', 'discreto', 'tela')
call s:h('Folded', 'discreto', 'faixa')
call s:h('FoldColumn', 'tenue', 'tela')
call s:h('VertSplit', 'fio', 'tela')
call s:h('WinSeparator', 'fio', 'tela')
call s:h('StatusLine', 'texto', 'faixa')
call s:h('StatusLineNC', 'discreto', 'faixa')
call s:h('TabLine', 'discreto', 'faixa')
call s:h('TabLineFill', 'discreto', 'faixa')
call s:h('TabLineSel', 'forte', 'tela', 'bold')
call s:h('Visual', '', 'selecao')
call s:h('Search', 'foco', 'selecao')
call s:h('IncSearch', 'tela', 'foco')
call s:h('CurSearch', 'tela', 'foco')
call s:h('MatchParen', 'foco', '', 'bold')
call s:h('Pmenu', 'texto', 'faixa')
call s:h('PmenuSel', 'forte', 'selecao')
call s:h('PmenuSbar', '', 'faixa')
call s:h('PmenuThumb', '', 'fio')
call s:h('NormalFloat', 'texto', 'faixa')
call s:h('FloatBorder', 'fio', 'faixa')
call s:h('WildMenu', 'forte', 'selecao')
call s:h('QuickFixLine', '', 'selecao')
call s:h('NonText', 'fio')
call s:h('SpecialKey', 'fio')
call s:h('EndOfBuffer', 'tela')
call s:h('Conceal', 'discreto')
call s:h('Directory', 'vinculo')
call s:h('Title', 'forte', '', 'bold')
call s:h('ErrorMsg', 'prazo')
call s:h('WarningMsg', 'atencao')
call s:h('MoreMsg', 'rotulo')
call s:h('ModeMsg', 'rotulo')
call s:h('Question', 'foco')
call s:h('SpellBad', '', '', 'underline')
call s:h('SpellCap', '', '', 'NONE')
call s:h('SpellLocal', '', '', 'NONE')
call s:h('SpellRare', '', '', 'NONE')
call s:h('DiffAdd', 'concluido', 'faixa')
call s:h('DiffChange', 'texto', 'faixa')
call s:h('DiffDelete', 'prazo', 'faixa')
call s:h('DiffText', 'foco', 'selecao')

call s:h('Comment', 'discreto')
call s:h('Constant', 'atencao')
call s:h('String', 'concluido')
call s:h('Identifier', 'citacao')
call s:h('Function', 'texto', '', 'bold')
call s:h('Statement', 'rotulo')
call s:h('PreProc', 'registro')
call s:h('Type', 'vinculo')
call s:h('Special', 'registro')
call s:h('Delimiter', 'discreto')
call s:h('Underlined', 'vinculo', '', 'underline')
call s:h('Error', 'prazo')
call s:h('Todo', 'atencao')
call s:h('Ignore', 'tenue')

call s:h('orgTitulo', 'forte', '', 'bold')
call s:h('orgNivel1', 'forte', '', 'bold')
call s:h('orgNivel2', 'texto', '', 'bold')
call s:h('orgNivel3', 'texto', '', 'bold')
call s:h('orgData', 'atencao')
call s:h('orgCitacao', 'citacao')
call s:h('orgBloco', 'rotulo')
call s:h('orgNegrito', 'forte', '', 'bold')
call s:h('orgItalico', 'texto', '', 'italic')
call s:h('orgCodigo', 'registro')
call s:h('StudiumPrazo', 'discreto', '', 'italic')
call s:h('StudiumAtraso', 'prazo', '', 'italic')

delfunction s:h
unlet s:tinta
)STUDIUM~")},
{"editors/vim/doc/studium.txt", std::string_view(R"STUDIUM~(*studium.txt*	Integração do Studium com Vim e Neovim

                                                                *studium*
Reconhece os documentos de um projeto do Studium e acrescenta, somente neles,
agenda, busca, referências e registro de versões. Fora de um projeto, nada
muda no editor. Seus arquivos de configuração não são alterados.

==============================================================================
COMANDOS                                                    *studium-comandos*

								    *:Studium*
:Studium		Abre o painel do projeto. Se foi o painel que abriu o
			editor, grava tudo e volta para ele.
								  *:StudiumIr*
:StudiumIr [nome]	Abre um documento ou uma entrada da agenda. Tab
			completa. Sem nome, mostra a lista.
								*:StudiumNota*
:StudiumNota [modelo] {título}
			Cria um documento e o abre. Modelos: nota, fichamento,
			hipotese, experimento, texto, revisao, reuniao,
			progresso.
							      *:StudiumAgenda*
:StudiumAgenda [assunto data hora]
			Agenda uma entrada: >
				:StudiumAgenda Reunião de orientação 23/12 14h
<			Sem argumentos, abre a agenda do projeto.
							       *:StudiumBusca*
:StudiumBusca {texto}	Procura no projeto e mostra o resultado na janela
			|quickfix|.
							      *:StudiumVersao*
:StudiumVersao [descrição]
			Grava os arquivos e registra uma versão.
							     *:StudiumConclui*
:StudiumConclui		Alterna o título atual entre TODO e DONE, com a data de
			conclusão.
								*:StudiumData*
:StudiumData [data]	Escreve uma data, ou troca a da linha. Aceita 30/06,
			sexta, +10d, +3s.

==============================================================================
TECLAS                                                        *studium-teclas*

Valem nos documentos do projeto, depois de <LocalLeader> (por padrão, \):

	si	ir para um documento		sv	registrar versão
	sn	novo documento			st	concluir ou reabrir
	sa	agendar				sd	escrever uma data
	sb	buscar				s+ s-	avançar, recuar a data
	ss	voltar ao painel

							     *studium-citacao*
Depois de [cite:@ use CTRL-X CTRL-O para completar com as chaves de
Bibliotheca/referencias.bib. A procura vale para chave, autoria e título.

==============================================================================
OPÇÕES                                                        *studium-opcoes*

	g:studium_programa		caminho do executável ("studium")
	g:studium_sem_mapas		1: não cria as teclas acima
	g:studium_sem_tema		1: não usa o tema ao abrir pelo painel
	g:studium_sem_estado		1: mantém a linha de estado do Vim
	g:studium_sem_avisos		1: não mostra "em 3 dias" ao lado das datas
	g:studium_sem_ortografia	1: não liga o corretor ortográfico

O tema pode ser usado em qualquer arquivo: >
	:colorscheme studium
<
Para levar o prazo do projeto à sua própria linha de estado, use
studium#ficha(), que devolve os dados do projeto: >
	let l:dias = get(studium#ficha(), 'days_left', '')
<
 vim:tw=78:ts=8:noet:ft=help:norl:

:StudiumCaptura [texto]   Captura um post-it Notae sem mudar o buffer.
<LocalLeader>sc          Abre a captura rápida.
)STUDIUM~")},
{"editors/vim/plugin/studium.vim", std::string_view(R"STUDIUM~(" Studium: integração com Vim 8.2+ e Neovim 0.8+.
" Instalação: studium editor instala vim (ou nvim). Nenhum arquivo seu é alterado.
" Ajuda: :help studium
if exists('g:loaded_studium') || &compatible || !exists('*json_decode')
  finish
endif
let g:loaded_studium = 1

command! -nargs=* -complete=customlist,studium#completa_ir StudiumIr call studium#ir(<q-args>)
command! -nargs=* -complete=customlist,studium#completa_nota StudiumNota call studium#nota(<q-args>)
command! -nargs=* StudiumCaptura call studium#captura(<q-args>)
command! -nargs=* StudiumAgenda call studium#agenda(<q-args>)
command! -nargs=+ StudiumBusca call studium#busca(<q-args>)
command! -nargs=* StudiumVersao call studium#versao(<q-args>)
command! -nargs=0 StudiumConclui call studium#conclui()
command! -nargs=0 StudiumBiblioteca call studium#biblioteca()
command! -nargs=? StudiumData call studium#data(<q-args>)
command! -nargs=0 Studium call studium#painel()

augroup studium
  autocmd!
  autocmd BufRead,BufNewFile *.org setfiletype org
  autocmd BufRead,BufNewFile,BufFilePost *.org,*.md,*.bib,*.txt call studium#ativar()
  autocmd BufWritePost *.org,*.bib call studium#gravado()
  autocmd TextChanged,InsertLeave *.org call studium#prazos()
  autocmd VimEnter * nested call studium#inicio()
augroup END
)STUDIUM~")},
{"shell/studium.bash", std::string_view(R"STUDIUM~(# Studium: completa comandos no bash.
# Instalado em ~/.local/share/bash-completion/completions/studium, ou: eval "$(studium completar bash)"
_studium() {
    local value rest quoted
    COMPREPLY=()
    while IFS=$'\t' read -r value rest; do
        printf -v quoted '%q' "$value"
        COMPREPLY+=("$quoted")
    done < <(studium __completar "${COMP_WORDS[@]:1:COMP_CWORD}" 2>/dev/null)
}
complete -o default -F _studium studium
)STUDIUM~")},
{"shell/studium.fish", std::string_view(R"STUDIUM~(# Studium: completa comandos no fish.
# Instalado em ~/.config/fish/completions/studium.fish, ou: studium completar fish | source
complete -c studium -f -a '(studium __completar (commandline -opc)[2..-1] (commandline -ct))'
)STUDIUM~")},
{"shell/studium.zsh", std::string_view(R"STUDIUM~(#compdef studium
# Studium: completa comandos no zsh.
# No ~/.zshrc, depois de compinit: eval "$(studium completar zsh)"
_studium() {
    local -a items
    local value description
    while IFS=$'\t' read -r value description; do
        items+=("${value//:/\\:}:${description}")
    done < <(studium __completar "${(@)words[2,CURRENT]}" 2>/dev/null)
    if (( ${#items} )); then _describe -V 'studium' items; else _files; fi
}
if [[ "${funcstack[1]}" == "_studium" ]]; then
    _studium "$@"
elif (( $+functions[compdef] )); then
    compdef _studium studium
fi
)STUDIUM~")},
{"templates/experimento.org", std::string_view(R"STUDIUM~(#+TITLE: {{title}}
#+AUTHOR: {{author}}
#+DATE: {{date}}
#+BIBLIOGRAPHY: {{bibliography}}
#+STUDIUM_PROJECT: {{project_id}}
#+STUDIUM_VISIBILITY: private

* Objetivo

* Hipótese associada

* Material e configuração
- Hardware:
- Firmware / commit:
- Software:
- Condições:

* Procedimento e critérios de aceitação

* Dados brutos (caminhos e unidades)

* Resultados

* Análise e limitações

* Conclusão e próximos testes
)STUDIUM~")},
{"templates/fichamento.org", std::string_view(R"STUDIUM~(#+TITLE: {{title}}
#+AUTHOR: {{author}}
#+DATE: {{date}}
#+BIBLIOGRAPHY: {{bibliography}}
#+STUDIUM_PROJECT: {{project_id}}
#+STUDIUM_VISIBILITY: private

* Referência (chave BibTeX, DOI, páginas)

* Problema investigado

* Fundamentação teórica

* Metodologia

* Resultados e evidências

* Limitações e análise crítica

* Aplicação à minha pesquisa

* Questões em aberto

#+PRINT_BIBLIOGRAPHY:
)STUDIUM~")},
{"templates/hipotese.org", std::string_view(R"STUDIUM~(#+TITLE: {{title}}
#+AUTHOR: {{author}}
#+DATE: {{date}}
#+BIBLIOGRAPHY: {{bibliography}}
#+STUDIUM_PROJECT: {{project_id}}
#+STUDIUM_VISIBILITY: private

* Identificação
:PROPERTIES:
:STATUS: proposta
:END:

* Problema

* Hipótese falsificável

* Justificativa teórica

* Variáveis e pressupostos

* Critérios de confirmação e refutação

* Experimentos planejados

* Ameaças à validade
)STUDIUM~")},
{"templates/nota.org", std::string_view(R"STUDIUM~(#+TITLE: {{title}}
#+AUTHOR: {{author}}
#+DATE: {{date}}
#+BIBLIOGRAPHY: {{bibliography}}
#+STUDIUM_PROJECT: {{project_id}}
#+STUDIUM_VISIBILITY: private

* Contexto

* Conceitos

* Exemplo ou demonstração

* Dúvidas e relações

* O que preciso revisar

* Referências
)STUDIUM~")},
{"templates/progresso.org", std::string_view(R"STUDIUM~(#+TITLE: {{title}}
#+AUTHOR: {{author}}
#+DATE: {{date}}
#+BIBLIOGRAPHY: {{bibliography}}
#+STUDIUM_PROJECT: {{project_id}}
#+STUDIUM_VISIBILITY: private

* Destinatário e finalidade

* Período abrangido

* Objetivos e progresso

* Resultados selecionados

* Limitações que devem acompanhar os resultados

* Próximas atividades

* Referências autorizadas

* Revisão de divulgação
- [ ] Conteúdo selecionado e conferido.
- [ ] Dados pessoais, caminhos e metadados revisados.
- [ ] Fontes e atribuições conferidas.

# Rascunho privado. A exportação seletiva ainda não está implementada.
)STUDIUM~")},
{"templates/reuniao.org", std::string_view(R"STUDIUM~(#+TITLE: {{title}}
#+AUTHOR: {{author}}
#+DATE: {{date}}
#+BIBLIOGRAPHY: {{bibliography}}
#+STUDIUM_PROJECT: {{project_id}}
#+STUDIUM_VISIBILITY: private

* Participantes

* Objetivos da reunião

* Discussão

* Decisões

* Ações
** TODO Definir responsáveis e prazos
)STUDIUM~")},
{"templates/revisao.org", std::string_view(R"STUDIUM~(#+TITLE: {{title}}
#+AUTHOR: {{author}}
#+DATE: {{date}}
#+BIBLIOGRAPHY: {{bibliography}}
#+STUDIUM_PROJECT: {{project_id}}
#+STUDIUM_VISIBILITY: private

* Conceito

* Questão para evocação ativa

* Resposta

* Aplicação ou exercício

* Erros e dúvidas

* Próxima revisão
)STUDIUM~")},
{"templates/texto.org", std::string_view(R"STUDIUM~(#+TITLE: {{title}}
#+AUTHOR: {{author}}
#+DATE: {{date}}
#+BIBLIOGRAPHY: {{bibliography}}
#+STUDIUM_PROJECT: {{project_id}}
#+STUDIUM_VISIBILITY: private

* Propósito e público

* Tese ou argumento central

* Desenvolvimento

* Evidências e referências

* Limitações

* Revisão do texto
- [ ] Argumentos apoiados por evidências.
- [ ] Referências verificadas.
- [ ] Coerência e clareza revisadas.

#+PRINT_BIBLIOGRAPHY:
)STUDIUM~")},
};
const unsigned kCount = sizeof kFiles / sizeof kFiles[0];
std::string_view find(std::string_view path) {
    for (const File& f : kFiles) if (f.first == path) return f.second;
    return {};
}
}
