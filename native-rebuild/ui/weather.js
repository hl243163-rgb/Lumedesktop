import {escapeHTML as h} from './dom.js';
import {settingsFrame,settingsSelect,syncSettingsSelect,settingsReset} from './settings-frame.js';
import {glassSettingsSection} from './glass-settings.js';
import {t} from './localization.js';

export const weatherStyles=()=>[['1',t('样式一','Style 1')],['2',t('样式二','Style 2')],['3',t('样式三','Style 3')],['4',t('样式四','Style 4')]];
const materials=()=>[['liquid-glass',t('液态玻璃','Liquid glass')],['frosted-glass',t('磨砂玻璃','Frosted glass')],['none',t('无材质','No material')]];
export const weatherCities=[
  ['auto','自动定位'],['beijing','北京'],['shanghai','上海'],['guangzhou','广州'],
  ['shenzhen','深圳'],['hangzhou','杭州'],['chengdu','成都'],['wuhan','武汉'],['nanjing','南京'],
  ['tianjin','天津'],['chongqing','重庆'],['xian','西安'],['suzhou','苏州'],['changsha','长沙'],
  ['zhengzhou','郑州'],['qingdao','青岛'],['dalian','大连'],['xiamen','厦门'],['fuzhou','福州'],
  ['harbin','哈尔滨'],['shenyang','沈阳'],['changchun','长春'],['kunming','昆明'],['hefei','合肥'],
  ['jinan','济南'],['ningbo','宁波'],['wuxi','无锡'],['taiyuan','太原'],['shijiazhuang','石家庄'],
  ['nanchang','南昌'],['nanning','南宁'],['guiyang','贵阳'],['lanzhou','兰州'],['urumqi','乌鲁木齐'],
  ['haikou','海口'],['hongkong','香港'],['taipei','台北'],['tokyo','东京'],['seoul','首尔'],
  ['singapore','新加坡'],['london','伦敦'],['newyork','纽约'],
];
export function customWeatherCityName(id) {
  if(typeof id!=='string'||!id.startsWith('custom:'))return '';
  const first=id.indexOf('|'),second=first>=0?id.indexOf('|',first+1):-1;
  return second>=0?id.slice(second+1):'';
}
function weatherCityOptions(state) {
  const autoName=state.weather.city==='auto'&&state.weatherData.cityName?state.weatherData.cityName:'';
  const options=weatherCities.map(([id,label])=>id==='auto'
    ?[id,autoName?t(`自动定位（${autoName}）`,`Automatic (${autoName})`):t('自动定位','Automatic')]
    :[id,label]);
  const current=state.weather.city||'auto';
  if(current.startsWith('custom:')) {
    const label=customWeatherCityName(current)||state.weatherData.cityName||t('自定义城市','Custom city');
    options.splice(1,0,[current,`${label}（${t('已选','Selected')}）`]);
  }
  return options;
}
function renderCitySearchResults(search,disabled) {
  if(!search)return '';
  if(search.loading)return `<div class="weather-city-results__hint">${h(t('正在搜索城市...','Searching cities...'))}</div>`;
  if(search.error==='network')return `<div class="weather-city-results__hint">${h(t('在线搜索失败，请检查网络或从上方列表选择城市','Online city search failed. Check your network or pick from the list above.'))}</div>`;
  if(search.query&&!search.results.length)return `<div class="weather-city-results__hint">${h(t('未找到匹配城市，可尝试输入市/区中文名或拼音','No matching cities found. Try a Chinese city name or pinyin.'))}</div>`;
  if(!search.results.length)return '';
  return search.results.map(item=>{
    const meta=[item.region,item.country].filter(Boolean).join(' · ');
    return `<button type="button" class="weather-city-result" data-weather-pick-city="${h(item.id)}" ${disabled?'disabled':''}><strong>${h(item.name)}</strong>${meta?`<span>${h(meta)}</span>`:''}</button>`;
  }).join('');
}
const locationFailed=state=>state.weather.enabled&&state.weather.city==='auto'&&state.weatherData.error==='location';
const locationButton=(action,label,hidden=false,disabled=false)=>
  `<button type="button" class="settings-reset-button clock-position-button" data-action="${action}" ${hidden?'hidden':''} ${disabled?'disabled':''}>${h(label)}</button>`;
export function weatherStatus(state) {
  if(state.weatherStatus==='saving')return '';
  if(state.weatherStatus==='loading')return t('正在读取设置...','Loading settings...');
  if(state.weatherStatus==='unavailable')return t('桌面宿主未连接，天气设置未保存','Desktop host disconnected. Weather settings were not saved.');
  if(state.weatherStatus==='error')return {
    runtime:t('天气组件启动失败，请检查安装文件','Could not start the weather widget. Check the installation files.'),
    layer:t('无法把天气组件放到桌面层，可能有更高权限的覆盖窗口；请关闭后重试','Could not place the weather widget on the desktop layer. A higher-privilege overlay may block it; close it and try again.'),
    save:t('天气设置保存失败，已恢复此前设置，请重试','Could not save weather settings. Previous settings restored. Please try again.'),
    rollback:t('天气组件恢复失败，请重新启用组件','Could not restore the weather widget. Enable it again.'),
  }[state.weatherError] || t('天气配置读取失败，当前使用默认设置；尚未保存','Could not load weather settings. Using defaults; not yet saved.');
  if(state.weatherLoadStatus==='recovered')return t('已从备份恢复天气配置，尚未保存到主配置','Weather settings restored from backup; not yet saved to the main configuration.');
  if(!state.weather.enabled)return '';
  if(state.weatherData.loading)return t('正在获取天气...','Fetching weather...');
  if(locationFailed(state))return state.weatherData.systemLocation==='off'?
    t('自动定位失败。可开启 Windows 定位后重试，或在上方手动选择城市。','Automatic location failed. Turn on Windows location and retry, or select a city above.'):
    t('暂时无法自动定位，请重试或在上方手动选择城市。','Automatic location is temporarily unavailable. Try again or select a city above.');
  if(state.weatherData.error)return state.weatherData.hasWeather?t('天气更新失败，显示上次天气','Weather update failed. Showing the last available weather.'):t('天气暂不可用，请稍后刷新','Weather is temporarily unavailable. Refresh later.');
  if(state.weatherData.cacheWriteFailed)return t('天气已更新，本地缓存保存失败','Weather updated, but the local cache could not be saved.');
  if(state.weatherMaterialStatus==='transparent-fallback')return t('当前使用兼容材质','Using a compatible material.');
  return '';
}
export function weatherNotice(state,{previousStatus,hasInlineStatus=false}={}) {
  if(hasInlineStatus)return null;
  if(['error','unavailable','recovered'].includes(state.weatherStatus))return weatherStatus(state);
  if(state.weatherStatus==='saved'&&previousStatus==='saving')return t('天气设置已应用并保存','Weather settings applied and saved');
  return null;
}
export function weatherPage(state,tab='settings') {
  const description=t('在桌面显示当前天气。','Display current weather on your desktop.');
  const disabled=state.weatherStatus==='saving',p=state.weather;
  const failed=locationFailed(state);
  const search=state.weatherCitySearch||{query:'',loading:false,results:[],error:''};
  const resultsHtml=renderCitySearchResults(search,disabled);
  const body=tab==='settings'?
    `<div class="setting-row"><label for="weather-city">${t('城市与地区','City & region')}</label>${settingsSelect('weather-city',t('城市与地区','City & region'),p.city||'auto',weatherCityOptions(state),disabled)}</div>`+
    `<div class="setting-row weather-city-search" data-weather-city-search><label for="weather-city-query">${t('搜索任意城市','Search any city')}</label><div class="weather-city-search__control"><div class="weather-city-search__bar"><input id="weather-city-query" type="search" class="weather-city-search__input" data-weather-city-input value="${h(search.query||'')}" placeholder="${h(t('输入城市名或拼音，如 三亚、大理','Enter city name or pinyin'))}" maxlength="64" ${disabled?'disabled':''}>${locationButton('weather-city-search',t('搜索','Search'),false,disabled||search.loading)}${locationButton('weather-refresh',t('刷新天气','Refresh'),false,disabled||state.weatherData.loading||!p.enabled)}</div><div class="weather-city-results" data-weather-city-results ${resultsHtml?'':'hidden'}>${resultsHtml}</div></div></div>`+
    `<div class="setting-row" data-weather-location-recovery ${failed?'':'hidden'}><label>${t('自动定位','Automatic location')}</label><div class="clock-position">${locationButton('weather-location-settings',t('打开定位设置','Open location settings'),state.weatherData.systemLocation!=='off')}${locationButton('weather-location-retry',t('重试定位','Retry location'),false,disabled||state.weatherData.loading)}</div></div>`+
    `<div class="setting-row"><label for="weather-style">${t('样式','Style')}</label>${settingsSelect('weather-style',t('样式','Style'),p.style||'1',weatherStyles(),disabled)}</div>`+
    `<div class="setting-row"><label for="weather-material">${t('材质设置','Material')}</label>${settingsSelect('weather-material',t('材质设置','Material'),p.material,materials(),disabled)}</div>`+
    glassSettingsSection('weather')+
    `${settingsReset('weather-reset',disabled)}`:
    `<div class="settings-details"><h3>${t('功能说明','About this widget')}</h3><p>${h(description)}</p><p>${t('组件可拖动、调整大小或锁定，位置随拖动保存。右键菜单或 F5 可刷新天气。退出 Lume 时组件一同关闭。','Drag, resize or lock the widget. Its position is saved when dragged. Refresh weather with the context menu or F5. The widget closes when you exit Lume.')}</p>`+
    `</div>`;
  return settingsFrame({title:t('天气','Weather'),description,tab,body,status:weatherStatus(state),error:state.weatherStatus==='error',scope:'weather'});
}
export function syncWeatherControls(root,state) {
  const disabled=state.weatherStatus==='saving';
  root.querySelectorAll('[data-action="weather-toggle"]').forEach(button=>{
    button.classList.toggle('checked',state.weather.enabled);
    button.setAttribute('aria-checked',String(state.weather.enabled));button.disabled=disabled;
  });
  syncSettingsSelect(root,'weather-city',state.weather.city||'auto',weatherCityOptions(state),disabled);
  syncSettingsSelect(root,'weather-style',state.weather.style||'1',weatherStyles(),disabled);
  syncSettingsSelect(root,'weather-material',state.weather.material,materials(),disabled);
  const search=state.weatherCitySearch||{query:'',loading:false,results:[],error:''};
  const input=root.querySelector('[data-weather-city-input]');
  if(input)input.disabled=disabled;
  const searchBtn=root.querySelector('[data-action="weather-city-search"]');
  if(searchBtn)searchBtn.disabled=disabled||search.loading;
  const refreshBtn=root.querySelector('[data-action="weather-refresh"]');
  if(refreshBtn)refreshBtn.disabled=disabled||state.weatherData.loading||!state.weather.enabled;
  const results=root.querySelector('[data-weather-city-results]');
  if(results){
    const html=renderCitySearchResults(search,disabled);
    results.innerHTML=html;
    results.hidden=!html;
  }
  const recovery=root.querySelector('[data-weather-location-recovery]');
  if(recovery) {
    recovery.hidden=!locationFailed(state);
    const settings=recovery.querySelector('[data-action="weather-location-settings"]');
    if(settings)settings.hidden=state.weatherData.systemLocation!=='off';
    const retry=recovery.querySelector('[data-action="weather-location-retry"]');
    if(retry)retry.disabled=disabled||state.weatherData.loading;
  }
  const reset=root.querySelector('[data-action="weather-reset"]');if(reset)reset.disabled=disabled;
  const status=root.querySelector('[data-settings-scope="weather"] .status');
  if(status) {
    status.textContent=weatherStatus(state);status.hidden=!status.textContent;
    status.setAttribute('role',state.weatherStatus==='error'?'alert':'status');
    status.classList.toggle('error',state.weatherStatus==='error');
  }
}
