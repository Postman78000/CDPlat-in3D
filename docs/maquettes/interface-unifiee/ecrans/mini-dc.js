// Moteur minimal pour afficher les maquettes hors de l'éditeur.
// Il remplit les {{trous}}, répète <sc-for>, affiche <sc-if> et relie les clics.
class DCLogic {
  constructor(props) { this.props = props; this.state = {}; }
  setState(patch) { Object.assign(this.state, patch); DC.render(); }
  forceUpdate() { DC.render(); }
}

const DC = {
  boot(Component) {
    const declared = JSON.parse(document.getElementById('dc-props').textContent || '{}');
    const props = {};
    for (const k in declared) {
      if (k[0] !== '$' && declared[k] && 'default' in declared[k]) props[k] = declared[k].default;
    }
    new URLSearchParams(location.search).forEach((v, k) => { props[k] = v; });
    this.c = new Component(props);
    this.tpl = document.getElementById('dc-tpl').content;
    this.app = document.getElementById('dc-app');
    this.render();
    if (this.c.componentDidMount) this.c.componentDidMount();
  },

  render() {
    const vals = this.c.renderVals();
    const frag = document.createDocumentFragment();
    for (const n of this.tpl.childNodes) this.walk(n, vals, frag);
    this.app.replaceChildren(frag);
  },

  look(path, scope) {
    path = path.trim();
    if (path === 'true') return true;
    if (path === 'false') return false;
    if (path === 'null') return null;
    if (/^-?\d+(\.\d+)?$/.test(path)) return +path;
    let v = scope;
    for (const p of path.split('.')) { if (v == null) return undefined; v = v[p]; }
    return v;
  },

  interp(s, scope) {
    const whole = s.match(/^\s*\{\{([^}]+)\}\}\s*$/);
    if (whole) return this.look(whole[1], scope);
    return s.replace(/\{\{([^}]+)\}\}/g, (_, p) => { const v = this.look(p, scope); return v == null ? '' : v; });
  },

  walk(n, scope, parent) {
    if (n.nodeType === 3) {
      const v = n.nodeValue.includes('{{') ? this.interp(n.nodeValue, scope) : n.nodeValue;
      parent.appendChild(document.createTextNode(v == null ? '' : String(v)));
      return;
    }
    if (n.nodeType !== 1) return;
    const tag = n.localName;
    if (tag === 'sc-for') {
      const list = this.interp(n.getAttribute('list'), scope) || [];
      const as = n.getAttribute('as') || 'item';
      list.forEach((it, i) => {
        const s = Object.create(scope); s[as] = it; s.$index = i;
        for (const c of n.childNodes) this.walk(c, s, parent);
      });
      return;
    }
    if (tag === 'sc-if') {
      if (this.interp(n.getAttribute('value'), scope)) for (const c of n.childNodes) this.walk(c, scope, parent);
      return;
    }
    const el = n.cloneNode(false);
    for (const a of [...n.attributes]) {
      if (a.name.startsWith('hint-')) { el.removeAttribute(a.name); continue; }
      if (!a.value.includes('{{')) continue;
      const v = this.interp(a.value, scope);
      if (/^on[a-z]+$/.test(a.name)) {
        el.removeAttribute(a.name);
        if (typeof v === 'function') el.addEventListener(a.name.slice(2), v);
      } else if (v == null || (v === false && !a.name.startsWith('aria-'))) el.removeAttribute(a.name);
      else el.setAttribute(a.name, String(v));
    }
    for (const c of n.childNodes) this.walk(c, scope, el);
    parent.appendChild(el);
  }
};
